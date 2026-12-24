# Passgen

Утилита для генерации криптографически стойких паролей и эвристической оценки их стойкости. Поддерживает CLI и HTTP API.

Учебный проект по дисциплине "Технологии распространения, развертывания и
сопровождения программного обеспечения".
Вариант №4 - генератор паролей. Цель проекта - пройти полный цикл разработки, распространения, развертывания и сопровождения приложения.

## Окружение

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

## Сборка и проверки

| Команда         | Назначение                                        |
| --------------- | ------------------------------------------------- |
| `make debug`    | Сборка Debug                                      |
| `make release`  | Сборка Release                                    |
| `make test`     | Все автоматизированные тесты                      |
| `make strict`   | Строгая компиляция                                |
| `make check`    | Строгая компиляция и статический анализ           |
| `make quality`  | ASan, UBSan, отчёт JUnit и контроль покрытия ядра |
| `make deb`      | Сборка DEB-пакета                                 |
| `make lint-deb` | Проверка DEB-пакета                               |
| `make docker-build` | Сборка Docker-образа из готового DEB-пакета |
| `make docker-test`  | Выполнение контейнерных smoke-тестов |

Исполняемый файл находится в `build/debug/passgen` или `build/release/passgen`.
Минимальное покрытие строк ядра - 70 %.

## Установка

После выполнения `make deb`:

```bash
sudo apt install "./dist/passgen_$(cat VERSION)_$(dpkg --print-architecture).deb"
```

Runtime зависимости устанавливаются автоматически.

```bash
sudo apt remove passgen # Сохранить конфигурацию
sudo apt purge passgen  # Удалить и конфигурацию
```

## CLI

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

### Конфигурация CLI

Приоритет параметров: аргументы CLI, файл `/etc/passgen/passgen.conf`, встроенные значения по умолчанию. Переменная `PASSGEN_CONFIG` позволяет указать другой путь к файлу конфигурации.

Подробная справка: `man passgen` (до установки - `man -l docs/passgen.1`).

## HTTP API

Запуск сервера с демонстрационным токеном в локальной среде:

```bash
APP_PORT=8080 APP_API_TOKEN=local-demo-token passgen serve
```

| Переменная      | Назначение                                                  |
| --------------- | ----------------------------------------------------------- |
| `APP_PORT`      | Порт 1-65535 (по умолчанию 8080)                            |
| `APP_API_TOKEN` | Обязательный токен: 1-256 символов из `A-Z a-z 0-9 . _ ~ -` |

| Метод     | Маршрут            | Назначение                    | Токен |
| --------- | ------------------ | ----------------------------- | ----- |
| GET, HEAD | `/health`          | Работоспособность             | Нет   |
| GET, HEAD | `/ready`           | Готовность                    | Нет   |
| GET, HEAD | `/version`         | Версия приложения и имя хоста | Нет   |
| POST      | `/api/v1/generate` | Генерация пароля              | Да    |
| POST      | `/api/v1/assess`   | Оценка стойкости              | Да    |

Примеры с использованием curl:

```bash
curl -fsS http://127.0.0.1:8080/health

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

Сервер слушает все IPv4-интерфейсы и завершает работу по SIGINT или SIGTERM.
HTTP без TLS и демонстрационный токен предназначены только для контролируемой локальной среды. В эксплуатации ограничьте доступ, используйте секретный токен и обеспечьте HTTPS на уровне обратного прокси.

Спецификация: [docs/openapi.yaml](docs/openapi.yaml).
После установки: `/usr/share/doc/passgen/openapi.yaml`.

## Docker

Сборка образа из готового DEB-пакета:

```bash
make deb
make docker-build
```

Запуск:

```bash
docker run --rm \
    -p 127.0.0.1:8080:8080 \
    -e APP_API_TOKEN=local-demo-token \
    passgen:$(cat VERSION)
```

Образ основан на Ubuntu 24.04. Приложение выполняется от непривилегированного пользователя с UID 10001.
Размер локально собранного образа: 34 MB.

Готовые образы публикуются в [Docker Hub](https://hub.docker.com/r/antondobrov/passgen).

```bash
docker pull antondobrov/passgen:0.3.0
```

Соответствующие исходные материалы сторонних компонентов публикуются в отдельном образе. Его имя хранится в метаданных
исполняемого образа:

```bash
docker image inspect \
    --format '{{index .Config.Labels "io.github.antondobrov.passgen.sources"}}' \
    antondobrov/passgen:0.3.0
```

Проверка работоспособности осуществляется через `/health`.

## CI/CD

GitHub Actions выполняет строгую сборку, тестирование и сборку DEB-пакета.
При отправке тега `v*` конвейер дополнительно собирает Docker-образ из проверенного DEB-пакета, выполняет smoke-тесты и публикует образ в Docker Hub. Образ получает два тега: версию приложения и короткий хеш коммита. GitHub Release создаётся после успешной публикации.
Слияние в `main` требует успешного прохождения обязательных проверок.

## Структура проекта

| Каталог / файл                     | Назначение                      |
| ---------------------------------- | ------------------------------- |
| `include/`, `src/`                 | Интерфейсы и реализация         |
| `tests/`                           | Автоматизированные тесты        |
| `docs/`                            | Man-страница и спецификация API |
| `packaging/`, `build_deb.sh`       | Пакетирование                   |
| `.devcontainer/`, `build-deps.txt` | Окружение разработки            |
| `VERSION`                          | Версия приложения               |

## Практические работы

| Работа | Назначение | Версия | Состояние |
| --- | --- | --- | --- |
| ПР № 1 | CLI и DEB-пакет | `v0.1.0` | Завершена |
| ПР № 2 | Тестирование, CI/CD | `v0.2.0` | Завершена |
| ПР № 3 | HTTP-сервис и Docker | `v0.3.0` | Завершена |
| ПР № 4 | Kubernetes и сопровождение | `v1.0.0` | Запланирована |

## Лицензия

Исходный код Passgen распространяется под Apache License 2.0, см. [LICENSE](LICENSE).
Информация о лицензиях включённого стороннего кода приведена в
[packaging/copyright](packaging/copyright).
