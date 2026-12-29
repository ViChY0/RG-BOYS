#include "PluginProcessor.h"
#include "PluginEditor.h"

using juce::int64;

RGProcessor::RGProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    startTimerHz (30);
}

RGProcessor::~RGProcessor() { stopTimer(); }

bool RGProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

static juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& src, double from, double to)
{
    const double ratio = from / to;
    const int len = (int) (src.getNumSamples() / ratio);
    juce::AudioBuffer<float> dst (2, len);
    for (int c = 0; c < 2; ++c)
    {
        const float* x = src.getReadPointer (juce::jmin (c, src.getNumChannels() - 1));
        float* y = dst.getWritePointer (c);
        for (int i = 0; i < len; ++i)
        {
            const double p = juce::jmin (i * ratio, (double) src.getNumSamples() - 1.001);
            y[i] = rg::readAt (x, src.getNumSamples(), p);
        }
    }
    return dst;
}

void RGProcessor::prepareToPlay (double sr, int)
{
    const juce::ScopedLock sl (modelLock);
    sampleRate = sr;
    const int size = (int) (sr * maxSeconds);
    if (capture.getNumSamples() != size)
    {
        armed = false;
        capLen = 0;
        capture.setSize (2, size);
        capture.clear();
    }

    if (dry.getNumSamples() > 1 && std::abs (clipRate - sr) > 0.5)
    {
        const double k = sr / clipRate;
        dry = resample (dry, clipRate, sr);
        for (auto& s : strokes) { s.start = (int) (s.start * k); s.end = (int) (s.end * k); }
        undoStack.clear();
        redoStack.clear();
        clipStart = (int64) (clipStart * k);
        clipRate = sr;
        render();
    }
    else if (dry.getNumSamples() == 0)
    {
        clipRate = sr;
    }
}

void RGProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int chans = juce::jmin (2, buffer.getNumChannels());
    if (chans == 0) return;

    int64 time = 0;
    double ppq = 0.0, bpm = 120.0;
    bool playing = false;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            playing = pos->getIsPlaying();
            time = pos->getTimeInSamples().orFallback (0);
            ppq  = pos->getPpqPosition().orFallback (0.0);
            bpm  = pos->getBpm().orFallback (120.0);
        }

    lastTime = time;
    lastPpq = ppq;
    capBpm = bpm;

    if (! playing)
    {
        if (armed && capLen > 0) { armed = false; finishPending = true; }
        playPos = -1;
        return;
    }

    if (armed)
    {
        int len = capLen.load();
        if (len == 0) { capStart = time; capPpq = ppq; }
        const int64 off = time - capStart.load();
        const int size = capture.getNumSamples();

        // Loop or jump backwards ends the take
        if (off < 0 || (len > 0 && off < len - n) || off >= size)
        {
            armed = false;
            finishPending = true;
            return;
        }

        const int count = (int) juce::jmin ((int64) n, size - off);
        for (int c = 0; c < 2; ++c)
        {
            if (off > len) capture.clear (c, len, (int) off - len);
            capture.copyFrom (c, (int) off, buffer, juce::jmin (c, chans - 1), 0, count);
        }
        capLen = juce::jmax (len, (int) off + count);
        playPos = (int) off + count;
        if (off + count >= size) { armed = false; finishPending = true; }
        return;
    }

    const juce::SpinLock::ScopedTryLockType lock (renderLock);
    if (! lock.isLocked() || rendered == nullptr) return;

    const auto& r = *rendered;
    const int64 first = time - r.start;
    const int size = r.audio.getNumSamples();
    playPos = (first >= 0 && first < size) ? (int) first : -1;

    for (int i = 0; i < n; ++i)
    {
        const int64 k = first + i;
        if (k < 0 || k >= size) continue;
        const float m = r.mask[(size_t) k];
        if (m <= 0.0f) continue;
        for (int c = 0; c < chans; ++c)
        {
            float* d = buffer.getWritePointer (c);
            d[i] += (r.audio.getSample (c, (int) k) - d[i]) * m;
        }
    }
}

void RGProcessor::timerCallback()
{
    if (finishPending.exchange (false))
        commitCapture();
}

void RGProcessor::toggleCapture()
{
    if (armed)
    {
        armed = false;
        if (capLen > 0) commitCapture();
    }
    else if (capture.getNumSamples() > 0)
    {
        finishPending = false;
        capLen = 0;
        armed = true;
    }
    sendChangeMessage();
}

void RGProcessor::commitCapture()
{
    const int len = capLen.load();
    if (len <= 0) return;
    juce::AudioBuffer<float> take (2, len);
    for (int c = 0; c < 2; ++c) take.copyFrom (c, 0, capture, c, 0, len);
    setClip (std::move (take), capStart.load(), capPpq.load(), capBpm.load());
}

void RGProcessor::setClip (juce::AudioBuffer<float>&& audio, int64 start, double ppq, double bpm)
{
    {
        const juce::ScopedLock sl (modelLock);
        dry = std::move (audio);
        clipStart = start;
        clipPpq = ppq;
        clipBpm = bpm;
        clipRate = sampleRate;
        strokes.clear();
        undoStack.clear();
        redoStack.clear();
        render();
    }
    sendChangeMessage();
}

void RGProcessor::render()
{
    const juce::ScopedLock sl (modelLock);
    std::shared_ptr<Rendered> next;
    if (dry.getNumSamples() > 0)
    {
        next = std::make_shared<Rendered>();
        next->audio.makeCopyOf (dry);
        next->mask.assign ((size_t) dry.getNumSamples(), 0.0f);
        next->start = clipStart;
        for (const auto& s : strokes)
            rg::applyStroke (next->audio, next->mask, s, clipRate, clipBpm);
    }

    std::shared_ptr<const Rendered> old = next;
    {
        const juce::SpinLock::ScopedLockType lock (renderLock);
        rendered.swap (old);
    } // the previous render is freed here, off the audio thread
}

void RGProcessor::pushHistory()
{
    undoStack.push_back (strokes);
    if (undoStack.size() > 64) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void RGProcessor::addStroke (rg::Stroke s)
{
    {
        const juce::ScopedLock sl (modelLock);
        if (s.end - s.start < 32) return;
        pushHistory();
        strokes.push_back (s);
        render();
    }
    sendChangeMessage();
}

void RGProcessor::eraseAt (int sample)
{
    {
        const juce::ScopedLock sl (modelLock);
        for (int i = (int) strokes.size() - 1; i >= 0; --i)
            if (sample >= strokes[(size_t) i].start && sample < strokes[(size_t) i].end)
            {
                pushHistory();
                strokes.erase (strokes.begin() + i);
                render();
                break;
            }
    }
    sendChangeMessage();
}

void RGProcessor::clearStrokes()
{
    {
        const juce::ScopedLock sl (modelLock);
        if (strokes.empty()) return;
        pushHistory();
        strokes.clear();
        render();
    }
    sendChangeMessage();
}

void RGProcessor::undo()
{
    {
        const juce::ScopedLock sl (modelLock);
        if (undoStack.empty()) return;
        redoStack.push_back (strokes);
        strokes = undoStack.back();
        undoStack.pop_back();
        render();
    }
    sendChangeMessage();
}

void RGProcessor::redo()
{
    {
        const juce::ScopedLock sl (modelLock);
        if (redoStack.empty()) return;
        undoStack.push_back (strokes);
        strokes = redoStack.back();
        redoStack.pop_back();
        render();
    }
    sendChangeMessage();
}

bool RGProcessor::loadFile (const juce::File& file)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples < 64) return false;

    const int len = (int) juce::jmin (reader->lengthInSamples, (int64) (reader->sampleRate * maxSeconds));
    juce::AudioBuffer<float> tmp (2, len);
    reader->read (&tmp, 0, len, 0, true, true);
    if (std::abs (reader->sampleRate - sampleRate) > 0.5)
        tmp = resample (tmp, reader->sampleRate, sampleRate);

    armed = false;
    // The dropped clip starts where the DAW cursor is
    setClip (std::move (tmp), lastTime.load(), lastPpq.load(), capBpm.load());
    return true;
}

juce::File RGProcessor::exportWav()
{
    std::shared_ptr<const Rendered> r;
    { const juce::SpinLock::ScopedLockType lock (renderLock); r = rendered; }
    if (r == nullptr) return {};

    juce::AudioBuffer<float> out;
    out.makeCopyOf (r->audio);
    const float peak = out.getMagnitude (0, out.getNumSamples());
    if (peak > 0.999f) out.applyGain (0.999f / peak);

    // Kept in Documents so the DAW project can still find the sample later
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RG BOYS");
    dir.createDirectory();
    auto file = dir.getNonexistentChildFile ("RGBOYS_" + juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S"), ".wav");

    auto stream = file.createOutputStream();
    if (stream == nullptr) return {};
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), clipRate, 2, 24, {}, 0));
    if (writer == nullptr) return {};
    stream.release(); // the writer owns it now
    writer->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    return file;
}

int RGProcessor::snapSample (int sample, bool roundUp) const
{
    const juce::ScopedLock sl (modelLock);
    const double beat = clipRate * 60.0 / juce::jmax (1.0, clipBpm);
    const double q = (clipPpq + sample / beat) * 4.0; // 1/16 grid
    const double snapped = roundUp ? std::ceil (q) : std::floor (q);
    return juce::jlimit (0, dry.getNumSamples(), (int) std::round ((snapped / 4.0 - clipPpq) * beat));
}

int RGProcessor::clipLength() const
{
    const juce::ScopedLock sl (modelLock);
    return dry.getNumSamples();
}

std::vector<rg::Stroke> RGProcessor::getStrokes() const
{
    const juce::ScopedLock sl (modelLock);
    return strokes;
}

void RGProcessor::getPeaks (std::vector<float>& peaks, int width, int from, int to) const
{
    const juce::ScopedLock sl (modelLock);
    peaks.assign ((size_t) juce::jmax (0, width), 0.0f);
    const int len = dry.getNumSamples();
    if (len == 0 || width <= 0) return;
    for (int x = 0; x < width; ++x)
    {
        const int a = juce::jlimit (0, len - 1, from + (int) ((juce::int64) (to - from) * x / width));
        const int b = juce::jlimit (a + 1, len, from + (int) ((juce::int64) (to - from) * (x + 1) / width));
        peaks[(size_t) x] = dry.getMagnitude (a, b - a);
    }
}

void RGProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    const juce::ScopedLock sl (modelLock);
    juce::ValueTree state ("RGBOYS");
    state.setProperty ("rate", clipRate, nullptr);
    state.setProperty ("bpm", clipBpm, nullptr);
    state.setProperty ("ppq", clipPpq, nullptr);
    state.setProperty ("start", clipStart, nullptr);

    for (const auto& s : strokes)
    {
        juce::ValueTree t ("S");
        t.setProperty ("fx", s.fx, nullptr);
        t.setProperty ("a", s.start, nullptr);
        t.setProperty ("b", s.end, nullptr);
        t.setProperty ("amt", s.amount, nullptr);
        t.setProperty ("fade", s.fadeMs, nullptr);
        state.appendChild (t, nullptr);
    }

    if (dry.getNumSamples() > 0)
    {
        juce::MemoryBlock audio;
        juce::FlacAudioFormat flac;
        auto* stream = new juce::MemoryOutputStream (audio, false);
        if (auto* w = flac.createWriterFor (stream, clipRate, 2, 24, {}, 5))
        {
            std::unique_ptr<juce::AudioFormatWriter> writer (w);
            writer->writeFromAudioSampleBuffer (dry, 0, dry.getNumSamples());
        }
        else
            delete stream;
        state.setProperty ("audio", audio, nullptr);
    }

    juce::MemoryOutputStream out (dest, false);
    state.writeToStream (out);
}

void RGProcessor::setStateInformation (const void* data, int size)
{
    const auto state = juce::ValueTree::readFromData (data, (size_t) size);
    if (! state.hasType ("RGBOYS")) return;

    {
        const juce::ScopedLock sl (modelLock);
        dry.setSize (2, 0);
        strokes.clear();
        undoStack.clear();
        redoStack.clear();
        clipRate = state.getProperty ("rate", 44100.0);
        clipBpm = state.getProperty ("bpm", 120.0);
        clipPpq = state.getProperty ("ppq", 0.0);
        clipStart = (juce::int64) state.getProperty ("start", 0);

        if (auto* block = state.getProperty ("audio").getBinaryData())
        {
            juce::FlacAudioFormat flac;
            std::unique_ptr<juce::AudioFormatReader> r (
                flac.createReaderFor (new juce::MemoryInputStream (*block, false), true));
            if (r != nullptr)
            {
                dry.setSize (2, (int) r->lengthInSamples);
                r->read (&dry, 0, dry.getNumSamples(), 0, true, true);
            }
        }

        for (const auto& t : state)
            strokes.push_back ({ (int) t["fx"], (int) t["a"], (int) t["b"],
                                 (float) t["amt"], (float) t["fade"] });
        render();
    }

    if (capture.getNumSamples() > 0 && std::abs (clipRate - sampleRate) > 0.5)
        prepareToPlay (sampleRate, 0);
    sendChangeMessage();
}

juce::AudioProcessorEditor* RGProcessor::createEditor() { return new RGEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RGProcessor(); }
