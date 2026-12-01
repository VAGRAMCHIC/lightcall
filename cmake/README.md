# CMake toolchains

## musl (`musl-toolchain.cmake`)

Кросс-компиляция / нативная сборка под **linux-musl**.

### Быстрый старт

```bash
# 1. Нужен musl-кросс-компилятор, например:
#    https://github.com/richfelker/musl-cross-make
#    или пакет x86_64-linux-musl-cross

# 2. Сборка (protocol + tests, без Qt/Opus)
rm -rf build-musl   # важно: чистая директория после смены toolchain
cmake -B build-musl \
  -DCMAKE_TOOLCHAIN_FILE=cmake/musl-toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DLIGHICALL_BUILD_CLIENT=OFF

cmake --build build-musl -j
ctest --test-dir build-musl --output-on-failure
```

### Переменные

| Переменная     | По умолчанию            | Описание                          |
|----------------|-------------------------|-----------------------------------|
| `MUSL_ROOT`    | авто-поиск              | Корень тулчейна                   |
| `MUSL_TRIPLE`  | `x86_64-linux-musl`     | Целевой triple                    |

Пример с явным путём:

```bash
cmake -B build-musl \
  -DCMAKE_TOOLCHAIN_FILE=cmake/musl-toolchain.cmake \
  -DMUSL_ROOT=$HOME/musl-cross \
  -DMUSL_TRIPLE=x86_64-linux-musl
```

### Замечания

- По умолчанию линковка **статическая** (`-static`) — удобно для Alpine и минимальных образов.
- Клиент с Qt под musl собрать сложнее: для musl-таргета обычно собирают только `protocol` + headless/tests, либо ставят Qt, собранный под musl.
- Для нативной сборки на Alpine Linux (где система уже musl) toolchain-файл можно не использовать — достаточно обычного `cmake -B build`.
