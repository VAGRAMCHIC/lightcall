# LighiCall Network Module

## Files

| File                  | Description                                      |
|-----------------------|--------------------------------------------------|
| `udp_socket.h/cpp`    | Cross-platform UDP socket (Windows + Linux/musl) |
| `network_engine.h/cpp`| High-level voice transport + stats + NACK/Ping   |

## Responsibilities

- Send/receive voice packets using the compact binary protocol
- Manage list of peers (group calls)
- Detect packet loss and send NACKs
- Measure RTT via Ping/Pong
- Send Receiver Reports once per second
- Deliver incoming Opus payloads via callback

## Typical wiring with AudioEngine

```cpp
lighicall::AudioEngine   audio;
lighicall::NetworkEngine net;

// When we encode a frame → send to network
audio.set_encoded_callback([&](const uint8_t* data, size_t len,
                               uint16_t seq, uint8_t ts, bool dtx, bool marker) {
    net.send_voice(data, len, seq, ts, dtx, marker);
});

// When network receives a voice packet → push to audio
net.set_voice_callback([&](const uint8_t* payload, size_t len,
                           uint16_t seq, bool fec, bool dtx, bool marker) {
    audio.push_remote_packet(payload, len, seq, fec);
});

net.start(0);               // bind ephemeral port
audio.init(32000);
audio.start();

// After signaling gives us peer address:
net.add_peer("user_42", {"203.0.113.10", 54321});
```

## Notes

- Currently one-to-many send (all peers) or targeted `send_voice_to`
- Jitter buffer is still minimal (lives partly in AudioEngine ring buffer)
- Retransmission on NACK is not implemented yet (no packet history)
- Thread model: one dedicated receive thread + non-blocking socket
