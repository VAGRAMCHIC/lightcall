# LighiCall

Лёгкий кросс-платформенный голосовой чат (Linux musl + Windows).

## Возможности (текущий статус)

- Свой компактный бинарный протокол (4 байта overhead)
- Opus (VOIP, DTX, FEC)
- miniaudio (захват/воспроизведение)
- UDP P2P + базовая статистика, NACK, Ping/Pong
- Минимальный Qt UI
- Jitter buffer (target 60ms)
- Юнит-тесты протокола и ring buffer

## Структура

```
lighicall/
├── cmake/
│   └── musl-toolchain.cmake   # toolchain для linux-musl
├── protocol/                  # Бинарный протокол
├── client/
│   └── src/
│       ├── audio/             # miniaudio + Opus + ring buffer
│       ├── net/               # UDP + NetworkEngine
│       ├── app/               # CallController (склейка)
│       ├── ui/                # Qt MainWindow
│       └── main.cpp
├── tests/                     # Юнит-тесты
└── server/                    # (пока пусто, планируется Go)
```

## Сборка

### Зависимости

- CMake ≥ 3.16
- C++20 компилятор
- libopus
- Qt 6 (Widgets + Network)
- miniaudio (уже лежит в репозитории)

```bash
# Пример (Ubuntu/Debian)
sudo apt install cmake g++ libopus-dev qt6-base-dev

mkdir build && cd build
cmake .. -DLIGHICALL_BUILD_TESTS=ON
cmake --build . -j
ctest --output-on-failure
```

### Сборка под musl

```bash
# Нужен musl cross-toolchain (musl-cross-make или аналог)
cmake -B build-musl \
  -DCMAKE_TOOLCHAIN_FILE=cmake/musl-toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DLIGHICALL_BUILD_CLIENT=OFF

cmake --build build-musl -j
```

Подробности — в `cmake/README.md`.

### Запуск клиента

```bash
./client/lighicall_client
```

1. Нажми **Start** (порт 0 = любой свободный)
2. Узнай свой порт из статуса
3. На втором экземпляре укажи IP:порт первого и нажми **Add Peer**
4. Аналогично добавь обратного пира
5. Говори

## Архитектура (кратко)

```
Микрофон → AudioEngine → Opus encode → NetworkEngine → UDP
                                                      ↓
Колонки  ← AudioEngine ← Opus decode ← NetworkEngine ← UDP
```

## Дальше

- Сигналинг (WebSocket) + Go-сервер
- Адаптивный битрейт
- Relay при невозможности P2P
