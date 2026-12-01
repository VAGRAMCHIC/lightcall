# LighiCall — Voice Protocol

Лёгкий бинарный протокол для голосового чата LighiCall.

## Голосовой пакет (UDP)

```
Offset  Size  Field
0       1     header
              bits 7-6 : 00 = voice
              bit  5   : FEC
              bit  4   : Marker (начало речи)
              bit  3   : DTX
              bits 2-0 : reserved
1       2     sequence          uint16
3       1     timestamp         uint8 (единицы 20 мс)
4       N     payload           Opus frame
```

**Overhead: 4 байта**

## Control-пакеты

```
0       1     header            bits 7-6 = 01 (control)
1       1     subtype
2       N     data
```

### Subtypes

| Value | Name             | Description                  |
|-------|------------------|------------------------------|
| 0x01  | Receiver Report  | highest seq, lost, jitter, rtt |
| 0x02  | NACK             | list of missing sequences    |
| 0x03  | Ping             | RTT measurement              |
| 0x04  | Pong             | answer to Ping               |

## Сигналинг (WebSocket, JSON)

Сообщения используют короткие ключи.

Примеры — см. основной документ проектирования.
