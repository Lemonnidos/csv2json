# csv2json

Вариант 14: конвертер CSV в JSON.

Консольная программа на C (C11). Читает CSV-файл с заголовком и выводит JSON: массив объектов, где ключи — названия колонок из первой строки, а значения — ячейки остальных строк.

## Сборка

    sudo apt install $(cat build-deps.txt)
    cmake -S . -B build
    cmake --build build- ПР 2: тесты в CTest, санитайзеры и покрытие, cppcheck, конвейер GitHub Actions, защита ветки main, выпуск релиза по тегу.

## Тесты

    sudo apt install gcovr cppcheck
    cmake -S . -B build/test -DCMAKE_BUILD_TYPE=Debug \
        -DCMAKE_C_FLAGS="--coverage -fsanitize=address,undefined -fno-sanitize-recover=all" \
        -DCMAKE_EXE_LINKER_FLAGS="--coverage -fsanitize=address,undefined"
    cmake --build build/test
    ctest --test-dir build/test --output-on-failure
    gcovr --root . --filter src/core --fail-under-line 70 build/test
    cppcheck --enable=warning,style,performance --inline-suppr --error-exitcode=1 -q src

## Выпуск версии

1. Записать новую версию в VERSION и добавить запись в packaging/changelog.
2. Влить изменения в main через pull request.
3. Поставить тег и отправить его: `git tag -a vX.Y.Z -m "..."`, затем `git push origin vX.Y.Z`.

Конвейер соберет пакет и создаст релиз. Если VERSION не совпадает с тегом, сборка остановится.

## Сборка пакета

    ./build_deb.sh

Скрипт собирает релизную версию и создаёт пакет `dist/csv2json_0.2.0_amd64.deb`.
Зависимости пакета (`libcjson1`, `libcsv3`) определяются автоматически.

## Установка

    sudo apt install ./dist/csv2json_0.2.0_amd64.deb
    csv2json --version

Удаление с сохранением файла настроек:

    sudo apt remove csv2json

Полное удаление вместе с файлом настроек `/etc/csv2json/csv2json.conf`:

    sudo apt purge csv2json

## Использование

    csv2json convert [-d РАЗДЕЛИТЕЛЬ] [-o ФАЙЛ] ФАЙЛ.csv
    csv2json --help
    csv2json --version

- `-d`, `--delimiter` — разделитель полей: один символ (по умолчанию `,`) или `\t` для табуляции.
- `-o`, `--output` — записать JSON в файл, а не в стандартный вывод.

Примеры:

    ./build/csv2json convert examples/people.csv
    ./build/csv2json convert -d ';' examples/people_semicolon.csv
    ./build/csv2json convert -o result.json examples/people.csv

Код возврата: 0 — успех, 1 — ошибка чтения или разбора, 2 — неверные аргументы. Сообщения об ошибках выводятся в stderr.

Все значения в JSON — строки: типы данных программа не определяет.

## Файл настроек

Параметры по умолчанию читаются из `/etc/csv2json/csv2json.conf` (строки вида `ключ=значение`, строки с `#` — комментарии). Поддерживается ключ `delimiter` — разделитель по умолчанию. Параметр командной строки приоритетнее файла, а отсутствие файла не является ошибкой.

Для проверки путь к файлу можно задать переменной окружения `CSV2JSON_CONF`.

## Что сделано

- ПР 1: репозиторий, программа, сборка CMake, файл настроек, deb-пакет, проверка установки и удаления.

- ПР 2: тесты в CTest, санитайзеры и покрытие, cppcheck, конвейер GitHub Actions, защита ветки main, выпуск релиза по тегу.

## Тесты

    sudo apt install gcovr cppcheck
    cmake -S . -B build/test -DCMAKE_BUILD_TYPE=Debug \
        -DCMAKE_C_FLAGS="--coverage -fsanitize=address,undefined -fno-sanitize-recover=all" \
        -DCMAKE_EXE_LINKER_FLAGS="--coverage -fsanitize=address,undefined"
    cmake --build build/test
    ctest --test-dir build/test --output-on-failure
    gcovr --root . --filter src/core --fail-under-line 70 build/test
    cppcheck --enable=warning,style,performance --inline-suppr --error-exitcode=1 -q src

## Выпуск версии

1. Записать новую версию в VERSION и добавить запись в packaging/changelog.
2. Влить изменения в main через pull request.
3. Поставить тег и отправить его: `git tag -a vX.Y.Z -m "..."`, затем `git push origin vX.Y.Z`.

Конвейер соберет пакет и создаст релиз. Если VERSION не совпадает с тегом, сборка остановится.
