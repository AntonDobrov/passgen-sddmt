# Passgen

Утилита для генерации криптографически стойких паролей и эвристической оценки их стойкости. Поддерживает CLI и HTTP API.

Учебный проект по дисциплине "Технологии распространения, развертывания и
сопровождения программного обеспечения".
Вариант №4 - генератор паролей. Цель проекта - пройти полный цикл разработки, распространения, развертывания и сопровождения приложения.

## Окружение и сборка

- Ubuntu 24.04 LTS;
- C++17, GCC, CMake;
- Библиотеки: libsodium, zxcvbn-c, libmicrohttpd и nlohmann/json;
- Для интеграционных тестов необходим Python 3.

VS Code Dev Containers: откройте репозиторий с установленным расширением [Dev Containers](https://marketplace.visualstudio.com/items?itemName=ms-vscode-remote.remote-containers) и выполните `Dev Containers: Rebuild and Reopen in Container`.

Ubuntu 24.04 / WSL2: установите зависимости в корне репозитория:

```bash
sudo apt update
xargs -a build-deps.txt sudo apt install -y
```

| Команда                                 | Назначение                                  |
| --------------------------------------- | ------------------------------------------- |
| `make debug`, `make release`            | Сборка Debug и Release                      |
| `make test`                             | Автоматизированные тесты                    |
| `make strict`, `make check`             | Строгая компиляция и статический анализ     |
| `make quality`                          | ASan, UBSan, JUnit и контроль покрытия ядра |
| `make deb`, `make lint-deb`             | Сборка и проверка DEB-пакета                |
| `make docker-build`, `make docker-test` | Сборка образа из DEB и smoke-тесты          |

Исполняемый файл находится в `build/debug/passgen` или `build/release/passgen`.
Минимальное покрытие строк ядра - 70 %.

## Установка и CLI

Скачайте DEB-пакет из GitHub Releases и установите через `sudo apt install ./passgen_*.deb` (если в каталоге находится один пакет), либо соберите его:

```bash
make deb
sudo apt install "./dist/passgen_$(cat VERSION)_$(dpkg --print-architecture).deb"
```

Runtime зависимости устанавливаются автоматически.


```bash
passgen generate
passgen generate --length 32 --classes luds
passgen generate --classes lower,digits
printf '%s\n' 'example123' | passgen assess
passgen --help
passgen --version
```

Поддерживаемая длина генерации - 1-1024 символа.
Классы символов:

| Полное имя | Краткое имя | Класс                     |
| ---------- | ----------- | ------------------------- |
| `lower`    | `l`         | Строчные латинские буквы  |
| `upper`    | `u`         | Прописные латинские буквы |
| `digits`   | `d`         | Цифры                     |
| `special`  | `s`         | Специальные символы       |

Оценка стойкости принимает пароли из 1-100 печатных ASCII-символов.
Не передавайте реальные пароли через аргументы или историю команд оболочки.

Приоритет параметров: аргументы CLI, файл `/etc/passgen/passgen.conf`, встроенные значения по умолчанию. Переменная `PASSGEN_CONFIG` позволяет указать другой путь к файлу конфигурации.
Подробная справка: `man passgen` (до установки - `man -l docs/passgen.1`).

Удаление: `sudo apt remove passgen`; вместе с конфигурацией - `sudo apt purge passgen`.

## HTTP API
Запуск сервера с демонстрационным токеном в локальной среде:

```bash
APP_PORT=8080 APP_API_TOKEN=local-demo-token passgen serve
```

`APP_PORT` - порт 1-65535 (по умолчанию 8080).
`APP_API_TOKEN` - обязательный токен из 1-256 символов набора `A-Za-z0-9._~-`.

| Метод     | Маршрут            | Назначение                    | Токен |
| --------- | ------------------ | ----------------------------- | ----- |
| GET, HEAD | `/health`          | Работоспособность             | Нет   |
| GET, HEAD | `/ready`           | Готовность                    | Нет   |
| GET, HEAD | `/version`         | Версия приложения и имя хоста | Нет   |
| POST      | `/api/v1/generate` | Генерация пароля              | Да    |
| POST      | `/api/v1/assess`   | Оценка стойкости              | Да    |
Примеры с использованием curl:

```bash
curl -fsS http://127.0.0.1:8080/version

curl -fsS http://127.0.0.1:8080/api/v1/generate \
    -H 'Authorization: Bearer local-demo-token' \
    -H 'Content-Type: application/json' \
    -d '{"length":32,"classes":"luds"}'

curl -fsS http://127.0.0.1:8080/api/v1/assess \
    -H 'Authorization: Bearer local-demo-token' \
    -H 'Content-Type: application/json' \
    -d '{"password":"example123"}'
```

HTTP API не использует настройки генерации из конфигурационного файла CLI.
Все параметры передаются явно в JSON. Версия API не зависит от версии приложения.
Спецификация - [docs/openapi.yaml](docs/openapi.yaml), после установки - `/usr/share/doc/passgen/openapi.yaml`.
HTTP без TLS и демонстрационный токен предназначены только для контролируемой локальной среды. В эксплуатации ограничьте доступ, используйте секретный токен и обеспечьте HTTPS на уровне обратного прокси.

## Docker

Опубликованные образы: [antondobrov/passgen](https://hub.docker.com/r/antondobrov/passgen).

```bash
docker run --rm -p 127.0.0.1:8080:8080 -e APP_API_TOKEN=local-demo-token antondobrov/passgen:1.0.1
```

Локальная сборка:

```bash
make deb
make docker-build
make docker-test
docker image ls passgen
```

Размер локальной сборки версии 0.3.0 составлял 34 MB. Размер текущего образа можно проверить через `docker image ls`. Исполняемый образ работает от непривилегированного пользователя и содержит HEALTHCHECK.

Для опубликованного образа ссылка на соответствующие исходные материалы
записана в метаданных:

```bash
docker pull antondobrov/passgen:1.0.1
docker image inspect --format '{{index .Config.Labels "io.github.antondobrov.passgen.sources"}}' antondobrov/passgen:1.0.1
```

## Kubernetes

Для локального развёртывания необходимы Docker, kind и kubectl.
Манифесты находятся в `k8s/`. Проверенная версия образа - `1.0.1`.

```bash
# Если кластер ещё не создан:
kind create cluster --name passgen

kubectl --context kind-passgen get nodes
kubectl --context kind-passgen apply -f k8s/namespace.yaml

# Сокращение для дальнейших команд (выполнить в каждом новом терминале Bash).
k() { kubectl --context kind-passgen -n passgen "$@"; }
```

Создайте Secret перед первым развёртыванием. Если он уже существует, используйте имеющийся. Не создавайте новый токен при каждом запуске.

```bash
(
    set -e
    IFS= read -rs -p 'API token: ' token
    printf '\n'
    [[ "$token" =~ ^[A-Za-z0-9._~-]{1,256}$ ]] || exit 1
    token_file=$(mktemp)
    trap 'rm -f -- "$token_file"' EXIT
    printf '%s' "$token" > "$token_file"
    k create secret generic passgen-secret --from-file=APP_API_TOKEN="$token_file"
)
```

```bash
k apply -f k8s/
k rollout status deployment/passgen --timeout=180s
k get deployment,rs,pods,svc
k get endpointslices -l kubernetes.io/service-name=passgen
```

Ожидается Deployment с двумя доступными репликами и Service типа ClusterIP.
Порт приложения передаётся через ConfigMap, токен - через Secret.
На реплику выделены requests CPU 50m и памяти 32Mi, limits CPU 250m и
памяти 64Mi. Readiness использует `/ready`, liveness - `/health`.

Для локального доступа:

```bash
k port-forward svc/passgen 8080:80
# В другом терминале:
curl -fsS http://127.0.0.1:8080/health
```

## Эксплуатация

Все демонстрационные операции ниже выполняются только в локальном кластере kind. В рабочем окружении изменение конфигурации выполняется согласованно с владельцем сервиса.

### Наблюдение и балансировка

В отдельном терминале запустите наблюдателя:

```bash
k run passgen-observer --rm -it --restart=Never \
    --image=antondobrov/passgen:1.0.1 \
    --labels=app.kubernetes.io/name=passgen-observer \
    --overrides='{"apiVersion":"v1","spec":{"automountServiceAccountToken":false}}' \
    --command -- sh -c 'while true; do
      curl -fsS --connect-timeout 2 --max-time 3 http://passgen/version ||
        printf "REQUEST FAILED\n"
      echo; sleep 0.5
    done'
```

Ответы должны содержать имена обеих реплик и версию приложения. Оставьте наблюдателя работающим на время операций. Завершение - Ctrl+C; если Pod остался, выполните `k delete pod passgen-observer --ignore-not-found`.

### Самовосстановление

```bash
k get pods -l app.kubernetes.io/name=passgen
# Подставьте имя одной работающей реплики:
pod='passgen-...'
k delete pod "$pod"
k get pods -l app.kubernetes.io/name=passgen -w
```

ReplicaSet создаст замену. После восстановления двух реплик завершите наблюдение за Pod (Ctrl+C). В эксперименте не должно быть ошибок запросов к Service.

### Масштабирование

```bash
k scale deployment/passgen --replicas=3
k rollout status deployment/passgen --timeout=180s
k get deployment,rs,pods

k apply -f k8s/deployment.yaml
k rollout status deployment/passgen --timeout=180s
k get deployment,rs,pods
```

Число реплик увеличивается до трёх и возвращается к двум согласно манифесту. Изменение только количества реплик не создаёт новую ревизию шаблона Pod.

### Обновление и откат

Перед обновлением сохраните проверенный манифест и текущую ревизию:

```bash
backup=$(mktemp --suffix=.yaml)
cp k8s/deployment.yaml "$backup"
revision=$(k get deployment passgen \
    -o jsonpath='{.metadata.annotations.deployment\.kubernetes\.io/revision}')
k rollout history deployment/passgen
```

Проверьте наличие нового образа в реестре. Укажите его фиксированный тег в `k8s/deployment.yaml` и примените:

```bash
k diff -f k8s/deployment.yaml
k apply -f k8s/deployment.yaml
k rollout status deployment/passgen --timeout=180s
k get deployment,rs,pods
```

При Rolling Update с `maxUnavailable: 0` и `maxSurge: 1` новые Pod постепенно заменяют старые. `minReadySeconds: 5` отодвигает признание новой реплики доступной, а пятисекундный `preStop` даёт время на обновление маршрутизации перед завершением старого контейнера.

При проблемах выполните откат к сохранённой ревизии:

```bash
k rollout undo deployment/passgen --to-revision="$revision"
k rollout status deployment/passgen --timeout=180s
k rollout history deployment/passgen

cp "$backup" k8s/deployment.yaml
k apply -f k8s/deployment.yaml
k diff -f k8s/deployment.yaml
rm -f -- "$backup"
```

Откат восстанавливает шаблон Pod предыдущей ревизии. Повторное применение исходного манифеста синхронизирует декларативное состояние. При успешном обновлении и проверке HTTP-ответов сохраните новый манифест в Git, резервную копию можно удалить.

### Неудачный выпуск

Для проверки в локальном кластере сохраните рабочую ревизию и манифест описанным выше способом. Укажите в манифесте несуществующий тег образа и примените:

```bash
k apply -f k8s/deployment.yaml
k get pods -l app.kubernetes.io/name=passgen
# Подставьте имя Pod с ошибкой загрузки образа:
failed_pod='passgen-...'
k describe pod "$failed_pod"
k rollout status deployment/passgen --timeout=30s
```

Ожидаются `ErrImagePull` или `ImagePullBackOff` и тайм-аут ожидания обновления. Две старые реплики должны продолжить обслуживать запросы. Выполните описанный выше откат и восстановите рабочий манифест. Не коммитьте несуществующий тег.

### Диагностика

| Команда                                              | Назначение                                                   |
| ---------------------------------------------------- | ------------------------------------------------------------ |
| `k get pods -o wide`                                 | Состояние, IP и количество перезапусков                      |
| `k describe pod <pod-name>`                          | Состояние контейнера, пробы, события                         |
| `k logs <pod-name> -c passgen --timestamps`          | Журнал приложения                                            |
| `k logs <pod-name> -c passgen --previous`            | Журнал предыдущего экземпляра контейнера, если он существует |
| `k get events --sort-by=.metadata.creationTimestamp` | События Kubernetes                                           |
| `k rollout history deployment/passgen`               | История ревизий Deployment                                   |

Для перезапуска проверьте в `describe` разделы `Last State`, `Reason`,
`Exit Code` и события Pod: например, `OOMKilled` означает завершение из-за
нехватки памяти. При нулевом числе перезапусков предыдущего журнала может не быть.
Отсутствие событий не доказывает отсутствия ошибок: события имеют ограниченный
срок хранения.

## CI/CD

GitHub Actions выполняет строгую сборку, тестирование и сборку DEB-пакета.
При отправке тега `v*` конвейер дополнительно собирает Docker-образ из проверенного DEB-пакета, выполняет smoke-тесты и публикует образ в Docker Hub. Образ получает два тега: версию приложения и короткий хеш коммита. GitHub Release создаётся после успешной публикации.
Слияние в `main` требует успешного прохождения обязательных проверок.

Развёртывание в локальном Kubernetes выполняется отдельно, после публикации
образа. Манифест хранит конкретную проверенную версию.

## Структура проекта

| Каталог / файл                     | Назначение                      |
| ---------------------------------- | ------------------------------- |
| `include/`, `src/`                 | Интерфейсы и реализация         |
| `tests/`                           | Автоматизированные тесты        |
| `docs/`                            | Man-страница и спецификация API |
| `packaging/`, `build_deb.sh`       | Пакетирование                   |
| `.devcontainer/`, `build-deps.txt` | Окружение разработки            |
| `ks8/`                             | Манифесты Kubernetes            |
| `VERSION`                          | Версия приложения               |

## Практические работы

| Работа | Назначение                 | Версия   | Состояние |
| ------ | -------------------------- | -------- | --------- |
| ПР № 1 | CLI и DEB-пакет            | `v0.1.0` | Завершена |
| ПР № 2 | Тестирование, CI/CD        | `v0.2.0` | Завершена |
| ПР № 3 | HTTP-сервис и Docker       | `v0.3.0` | Завершена |
| ПР № 4 | Kubernetes и сопровождение | `v1.0.1` | Завершена |

## Лицензия

Исходный код Passgen распространяется под Apache License 2.0, см. [LICENSE](LICENSE).
Информация о лицензиях включённого стороннего кода приведена в
[packaging/copyright](packaging/copyright).
