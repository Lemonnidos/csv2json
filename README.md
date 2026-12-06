# csv2json

Вариант 14: конвертер CSV в JSON.

Консольная программа на C (C11). Читает CSV-файл с заголовком и выводит JSON: массив объектов, где ключи — названия колонок из первой строки, а значения — ячейки остальных строк.

## Сборка

    sudo apt install $(cat build-deps.txt)
    cmake -S . -B build
    cmake --build build

## Сборка пакета

    ./build_deb.sh

Скрипт собирает релизную версию и создаёт пакет `dist/csv2json_1.0.1_amd64.deb`.
Зависимости пакета (`libcjson1`, `libcsv3`, `libmicrohttpd12t64`) определяются автоматически.

## Установка

    sudo apt install ./dist/csv2json_1.0.1_amd64.deb
    csv2json --version

Удаление с сохранением файла настроек:

    sudo apt remove csv2json

Полное удаление вместе с файлом настроек `/etc/csv2json/csv2json.conf`:

    sudo apt purge csv2json

## Использование

    csv2json convert [-d РАЗДЕЛИТЕЛЬ] [-o ФАЙЛ] ФАЙЛ.csv
    csv2json serve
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

## HTTP-сервер

`csv2json serve` запускает HTTP-сервер. Порт берется из переменной `APP_PORT` (по умолчанию 8080), токен из `APP_API_TOKEN`.

Адреса: `GET /health`, `GET /ready`, `GET /version`, `POST /api/convert` (CSV в теле запроса, заголовок `X-Api-Token`, разделитель в параметре `delimiter`).

## Docker

    ./build_deb.sh
    docker build --build-arg VERSION=$(cat VERSION) -t csv2json:1.0.1 .
    docker run -d -p 8080:8080 -e APP_API_TOKEN=secret csv2json:1.0.1

Образ собирается из готового .deb на ubuntu:24.04, программа запускается не от root. Размер образа: 127 МБ. Образ в Docker Hub: lemonnid/csv2json.

## Развертывание в Kubernetes

Нужны Docker, kind (проверено на v0.33.0) и kubectl (v1.37.0). Команды выполняются из корня репозитория.

    kind create cluster --name tsp
    kubectl get nodes
    kubectl apply -f k8s/namespace.yaml
    kubectl -n csv2json create secret generic csv2json-secret --from-literal=APP_API_TOKEN=$(openssl rand -hex 16)
    kubectl apply -f k8s/
    kubectl -n csv2json rollout status deployment/csv2json

Узел должен быть в состоянии `Ready`, развертывание — `successfully rolled out`. Токен создается командой и в репозиторий не попадает.

Манифесты в `k8s/`: Namespace, ConfigMap (порт `APP_PORT`), Deployment (3 реплики), Service (ClusterIP, порт 80). Порт 8080 указан и в пробах, и в Service, поэтому менять его нужно во всех трех файлах.

Проба готовности (`/ready`) убирает неготовый под из балансировки, не перезапуская его. Проба живучести (`/health`) после трех неудач подряд перезапускает контейнер.

Ресурсы заданы по замеру `docker stats` (простой 21 МиБ, поток CSV по 1 МБ — пик 57 МиБ и около одного ядра): запрошено 50m и 32Mi, предел 1 ядро и 128Mi. Предела памяти по оценке хватает для файлов примерно до 2 МБ; на больших файлах под может быть перезапущен (`OOMKilled`).

## Эксплуатация

### Проверка состояния

    kubectl -n csv2json get pods -o wide
    kubectl -n csv2json get svc

Все поды `csv2json-...` в состоянии `Running`, `READY 1/1`.

### Доступ к сервису

    kubectl -n csv2json port-forward svc/csv2json 8080:80

Команда пробрасывает порт и работает, пока не нажать Ctrl+C. Во втором терминале:

    TOKEN=$(kubectl -n csv2json get secret csv2json-secret -o jsonpath='{.data.APP_API_TOKEN}' | base64 -d)
    curl -s http://localhost:8080/version
    curl -s -X POST -H "X-Api-Token: $TOKEN" --data-binary @examples/people.csv http://localhost:8080/api/convert

Ожидаются версия с именем пода и JSON.

### Наблюдение за сервисом (балансировка)

Под `probe` каждые полсекунды запрашивает `/version` изнутри кластера:

    kubectl -n csv2json run probe --restart=Never --image=curlimages/curl -- sh -c 'while true; do curl -sS -m 2 http://csv2json/version; echo; sleep 0.5; done'
    kubectl -n csv2json logs probe --tail=10
    kubectl -n csv2json logs probe | grep -c '^curl'

В ответах чередуются имена разных подов. Последняя команда считает ошибки, ожидается `0`. После работы: `kubectl -n csv2json delete pod probe`.

### Самовосстановление

    kubectl -n csv2json delete pod ИМЯ_ПОДА
    kubectl -n csv2json get pods

Вместо удаленного пода сразу создается новый, запросы продолжают обслуживаться.

### Масштабирование

    kubectl -n csv2json scale deployment/csv2json --replicas=4
    kubectl -n csv2json get pods

Это быстрое временное изменение. Чтобы оно сохранилось, то же число нужно записать в `replicas` в `k8s/deployment.yaml` и выполнить `kubectl apply -f k8s/`.

### Обновление без простоя

Выпустить новую версию через конвейер (раздел «Выпуск версии»), указать ее тег в `image` в `k8s/deployment.yaml`, затем:

    kubectl apply -f k8s/
    kubectl -n csv2json rollout status deployment/csv2json

Поды заменяются по одному (`maxUnavailable: 0`, `minReadySeconds: 10`), перед остановкой старый под ждет 5 секунд. Ошибок в журнале `probe` нет. Тег `latest` не используется.

### Откат

    kubectl -n csv2json rollout history deployment/csv2json
    kubectl -n csv2json rollout undo deployment/csv2json
    kubectl -n csv2json rollout status deployment/csv2json
    kubectl -n csv2json rollout history deployment/csv2json --revision=НОМЕР

Возвращается предыдущая ревизия, в истории она получает новый номер; последняя команда с этим номером показывает ее образ. Предупреждение `Warning` про `kubectl apply` ожидаемо. После отката нужно исправить `image` в манифесте, иначе следующий `apply` снова установит отмененную версию.

### Неудачный выпуск

Признак — новый под в состоянии `ImagePullBackOff` или `ErrImagePull`, а `rollout status` не завершается. Старые поды продолжают работать.

    kubectl -n csv2json get pods
    kubectl -n csv2json describe pod ИМЯ_ПОДА

Причина видна в разделе `Events`. Устранение — откат и исправление манифеста (см. выше).

### Диагностика

    kubectl -n csv2json logs ИМЯ_ПОДА
    kubectl -n csv2json logs ИМЯ_ПОДА --previous
    kubectl -n csv2json get events --sort-by=.lastTimestamp
    kubectl -n csv2json describe pod ИМЯ_ПОДА

Журнал пода; журнал контейнера до перезапуска; события кластера; состояние пода. Причина перезапуска указана в `describe` в блоке `Last State`: `OOMKilled` — не хватило памяти, `Error` — программа завершилась с ошибкой, `Completed` — штатно остановлена по сигналу. Неудачи проб видны в событиях.

### Смена настроек и токена

После изменения `k8s/configmap.yaml`:

    kubectl apply -f k8s/
    kubectl -n csv2json rollout restart deployment/csv2json

Замена токена:

    kubectl -n csv2json delete secret csv2json-secret
    kubectl -n csv2json create secret generic csv2json-secret --from-literal=APP_API_TOKEN=$(openssl rand -hex 16)
    kubectl -n csv2json rollout restart deployment/csv2json

Поды перечитывают настройки только после перезапуска.

## Файл настроек

Параметры по умолчанию читаются из `/etc/csv2json/csv2json.conf` (строки вида `ключ=значение`, строки с `#` — комментарии). Поддерживается ключ `delimiter` — разделитель по умолчанию. Параметр командной строки приоритетнее файла, а отсутствие файла не является ошибкой.

Для проверки путь к файлу можно задать переменной окружения `CSV2JSON_CONF`.

## Что сделано

- ПР 1: репозиторий, программа, сборка CMake, файл настроек, deb-пакет, проверка установки и удаления.
- ПР 2: тесты в CTest, санитайзеры и покрытие, cppcheck, конвейер GitHub Actions, защита ветки main, выпуск релиза по тегу.
- ПР 3: HTTP-сервер, образ Docker, публикация образа в Docker Hub.
- ПР 4: манифесты Kubernetes, развертывание в кластере kind, обновление и откат, раздел «Эксплуатация».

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

1. Записать новую версию в VERSION и добавить запись в packaging/changelog; тот же номер указать в `image` в k8s/deployment.yaml.
2. Влить изменения в main через pull request.
3. Поставить тег и отправить его: `git tag -a vX.Y.Z -m "..."`, затем `git push origin vX.Y.Z`.

Конвейер соберет пакет, создаст релиз и отправит образ в Docker Hub. Если VERSION не совпадает с тегом, сборка остановится.
