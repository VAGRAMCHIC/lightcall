# LighiCall Audio Pipeline

## Components

| File              | Description                                      |
|-------------------|--------------------------------------------------|
| `ring_buffer.h`   | Lock-free SPSC ring buffer for PCM (int16)       |
| `opus_codec.h/cpp`| Thin wrapper around libopus (VOIP mode)          |
| `audio_engine.h/cpp` | Main engine: capture → encode, decode → playback |
| `miniaudio.h`     | Single-header audio I/O library                  |

## Design goals

- Low latency (5 ms periods)
- Low CPU (Opus complexity 5, DTX + FEC enabled)
- Minimal allocations on the audio callback path
- Clear separation: engine only deals with PCM ↔ Opus, network lives outside

## Signal flow

```
Microphone
    ↓ (miniaudio capture callback)
Accumulate 20 ms (960 samples @ 48 kHz)
    ↓
Opus encode (VOIP, DTX, FEC)
    ↓
EncodedCallback  →  network / protocol layer
```

```
Network packet
    ↓
push_remote_packet()  or  push_plc()
    ↓
Opus decode → RingBuffer
    ↓ (miniaudio playback callback)
Speakers
```

## Usage sketch

```cpp
lighicall::AudioEngine engine;

engine.set_encoded_callback([](const uint8_t* data, size_t len,
                               uint16_t seq, uint8_t ts, bool dtx, bool marker) {
    // pack into voice protocol and send via UDP
});

if (!engine.init(32000)) { /* error */ }
if (!engine.start())     { /* error */ }

// when packet arrives from network:
engine.push_remote_packet(payload, len, sequence, /*fec=*/false);

// when packet is lost:
engine.push_plc();
```

## Dependencies

- **libopus** (system or vcpkg/conan)
- **miniaudio** (already included as single header)
