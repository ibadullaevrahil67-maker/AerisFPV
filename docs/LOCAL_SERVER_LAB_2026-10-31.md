# Локальный сервер: возобновление, 2026-10-31

Пользователь подтвердил готовность перейти на собственный сервер. Подключение
клиента ещё не подтверждено. Код игровых функций не изменён; эксперименты
с движением или попаданиями в этом этапе не выполнялись. GUI-автоматизация
не использовалась.

## Сохранение исходного состояния

Прочитаны STATE.md, DIAGNOSTIC_REVIEW_2026-10-31.md и AGENTS.md.
Исходные изменения двух документов сохранены коммитом `0fa38c5`.
SHA-256 файлов до и после коммита совпали; посторонних изменений не было.
Существующий пакет `dist/AerisFPV-0.2.9-7af71d6e83eb` не заменялся.
Его EXE действительно проверен Get-FileHash: SHA-256
`CA9E17CAB3F61524FEFF481EFD6DE641371E0586E2E65BA2FBF21700D2C8508D`
совпал с build-manifest.json; source revision —
`7af71d6e83eb9778bf22a87f488622ee9a481d8b`.

## Реально выполненный запуск

Dedicated Server Steam Build `23454197`, SHA-256
`29FA1A156A99FB404B081465EC3C5BF9D44E535C93D8859A329B123D39B83341`.
Перед запуском проверены хеш, отсутствие другого процесса Dedicated Server
и отсутствие владельца UDP17877. Отдельная копия прежней lab-конфигурации:
имя `Aeris FPV Local Lab`, training, conquest, MinPlayers=1, MaxPlayers=2.
Загрузка этих настроек игровым миром отдельно не подтверждена.
Установка и исходная конфигурация игры не менялись.

Фактическая команда PowerShell (значения переменных сохранены ниже):

```powershell
$serverExe = 'C:\Program Files (x86)\Steam\steamapps\common\FPV Kamikaze Drone Dedicated Server\FPVKamikazeDrone\Binaries\Win64\FPVKamikazeDroneServer-Win64-Shipping.exe'
$labRoot = 'C:\Users\levitant\Documents\Codex\2026-10-30\c-users-levitant-documents-codex-2026\outputs\Aeris-FPV\build\server-lab-resume-20261031-130722'
$labUrl = $labRoot.Replace('\','/')
$serverArguments = @("/Game/Maps/ServerMap?Config=$labUrl/ServerConfig.ini", '-multihome=127.0.0.1', '-Port=17877', "-UserDir=$labUrl/user/", "-abslog=$labUrl/server.log", '-unattended', '-nullrhi', '-nosound')
$serverProcess = Start-Process -FilePath $serverExe -ArgumentList $serverArguments -WorkingDirectory $labRoot -WindowStyle Hidden -RedirectStandardOutput (Join-Path $labRoot 'stdout.log') -RedirectStandardError (Join-Path $labRoot 'stderr.log') -PassThru
```

Запуск: 16:07:22 по Москве, PID `28680`. После 12 секунд и повторно
после сборки фактически выполнены:

```powershell
Get-Process -Id 28680 | Select-Object Id,ProcessName,StartTime | ConvertTo-Json
Get-NetUDPEndpoint -OwningProcess 28680 | Select-Object LocalAddress,LocalPort,OwningProcess | ConvertTo-Json
```

Обе повторные проверки завершились успешно: живой процесс, UDP
`127.0.0.1:17877`, OwningProcess=28680. Это подтверждает процесс и локальный
listener, но не подключение клиента, авторитетный урон или принятие движения.
stdout/stderr пусты, server.log не создан. Полные аргументы и первоначальное
наблюдение — `build/server-lab-resume-20261031-130722/launch.json`.

## Базовая регрессия текущих исходников

Фактически выполнена команда из корня репозитория:

```powershell
.\build.ps1 -BuildDirectory build\release-final
```

Код завершения `0`; CTest `9/9`, 0 failures, 5.06 секунды. Сборка
`0.2.9-0fa38c56777b` осталась в build, не упаковывалась и не выдавалась
вместо действующего приложения. Проверены focus_handoff (12 изолированных
сценариев без активации рабочего стола), core (83), adapter (39),
teleport/session (38), Windows renderer, startup_without_instrumentation,
native ABI на собственном дочернем процессе, JS syntax и agent flow (89).
Renderer report: D3D11/DirectComposition, 6 страниц, 58 pixel states,
18 cached tab switches, 2 obstacle-toggle checks, 5 teleport-input checks.
Источники результатов: `build/release-final/test-results.xml`,
`Testing/Temporary/LastTest.log`, `renderer-check/renderer-report.json`
и `instrumentation-check/instrumentation-report.json` в том же build-каталоге.

## Следующий шаг

Пользователю предложено найти `Aeris FPV Local Lab` в списке выделенных
серверов; если игра предоставляет ввод адреса — использовать
`127.0.0.1:17877`. Наличие такого UI и отображение сервера не проверялись.
Нужен фактический результат подключения. После него сначала подтвердить
контролируемый сеанс, затем исследовать разрешённый серверный механизм
и сопоставить авторитетное состояние с клиентом. Наличие собственного
серверного EXE пока не доказывает наличие нужного API.

## Уточнение: сервер не виден в браузере, 16:13 по Москве

Пользователь сообщил, что сервера нет ни в одной из трёх категорий.
Первоначальный loopback-запуск не считается успешной публикацией сервера.
Повторная проверка Get-Process/Get-NetUDPEndpoint подтвердила только живой
PID28680 и локальный UDP listener; доказательства регистрации отсутствуют.

Для проверки гипотезы о привязке к loopback остановлен только собственный
lab-процесс. Перед остановкой Get-CimInstance подтвердил PID28680, точный
ExecutablePath и lab-путь в CommandLine. SHA-256 EXE проверен повторно.
Get-NetIPAddress подтвердил наличие Preferred-адреса `192.168.1.151`,
после остановки проверено освобождение UDP17877. Сетевые настройки Windows,
VPN, firewall и конфигурация установленной игры не менялись.

Выполнены `Stop-Process -Id 28680`, ожидание завершения, затем запуск:

```powershell
$serverArguments = @("/Game/Maps/ServerMap?Config=$labUrl/ServerConfig.ini", '-multihome=192.168.1.151', '-Port=17877', "-UserDir=$labUrl/user/", "-abslog=$labUrl/lan-server.log", '-log', '-unattended', '-nullrhi', '-nosound')
$serverProcess = Start-Process -FilePath $oldLaunch.exe -ArgumentList $serverArguments -WorkingDirectory $labRoot -WindowStyle Hidden -RedirectStandardOutput (Join-Path $labRoot 'lan-stdout.log') -RedirectStandardError (Join-Path $labRoot 'lan-stderr.log') -PassThru
```

Значения labRoot/labUrl и путь EXE прежние; `$oldLaunch.exe` взят из
сохранённого launch.json. Полные фактические аргументы нового запуска:
`build/server-lab-resume-20261031-130722/lan-launch.json`.
PowerShell-команда завершилась exit0. Новый PID `19364`, старт 16:13:53.
Через 15 секунд и при следующей проверке действительно наблюдались живой
процесс и UDP `192.168.1.151:17877` с OwningProcess=19364:

```powershell
Get-Process -Id 19364 | Select-Object Id,ProcessName,StartTime,WorkingSet64 | ConvertTo-Json
Get-NetUDPEndpoint -OwningProcess 19364 | Select-Object LocalAddress,LocalPort,OwningProcess | ConvertTo-Json
```

Журналы нового запуска также пусты, lan-server.log не создан несмотря на
флаг -log. VersionInfo обоих игровых EXE содержит только UE5-CL-0;
это не позволяет подтвердить или опровергнуть сетевую совместимость.
Две попытки веб-поиска документации завершились ошибкой соединения;
новых выводов о поддерживаемом подключении по IP из них не сделано.

Пользователю предложено повторно обновить список. Результат для LAN-запуска
ещё ожидается; смена bind-адреса не объявлена исправлением регистрации.
Новых сборок и тестов в этом уточнении нет: менялись только параметры
запуска lab и документация. Игровые функции не изменялись и не вызывались.

## Итог проверки LAN и переход к P2P, 16:20 по Москве

Пользователь повторно сообщил: сервера нет ни в одной из трёх категорий.
Изменение bind-адреса не решило проблему. На начало этого уточнения ещё раз
наблюдены живой PID19364 и LAN listener. Пустые shipping-журналы не дают
подтвердить загрузку выбранной карты и создание/публикацию сетевой сессии.
Причина отсутствия в браузере не установлена; NAT, фильтры, VPN или несовместимость
не объявляются доказанной причиной.

Найдено официальное объявление разработчика
[Update: Dedicated Servers & Admin Tools](https://steamcommunity.com/app/2707940/allnews/),
16 января 2026: для домашнего ПК рекомендован P2P-хостинг из самой игры;
в собственной P2P-сессии создатель становится администратором. Это основание
предложить другой штатный путь создания собственного матча, но не доказательство
диагноза нашего Dedicated Server. Пользователю предложено создать собственный
P2P-матч на стандартной карте без посторонних игроков и появиться солдатом.
На момент записи результат создания ещё ожидается. Действия в UI выполняет
пользователь; GUI-автоматизации не было.

Чтобы не держать ненужный lab-процесс, после проверки его ExecutablePath
и lab-пути в CommandLine выполнено:

```powershell
Stop-Process -Id 19364
Wait-Process -Id 19364 -Timeout 10 -ErrorAction SilentlyContinue
```

Первая немедленная проверка Get-CimInstance ещё перечисляла PID19364,
Get-NetUDPEndpoint уже не обнаруживал его listener. Защитная проверка
завершила PowerShell-команду exit1 (`Lab server did not stop`). Затем
отдельно реально выполнено:

```powershell
Start-Sleep -Seconds 2
Get-CimInstance Win32_Process -Filter 'ProcessId=19364'
Get-NetUDPEndpoint -ErrorAction Stop | Where-Object { $_.OwningProcess -eq 19364 -or $_.LocalPort -eq 17877 }
```

Повторная команда exit0, обе выборки пусты. Отсутствие процесса/listener
подтверждено 16:20:38 по Москве. Машинная запись:
`build/server-lab-resume-20261031-130722/shutdown.json`.
Клиент и Aeris не завершались; Windows networking/VPN/firewall не менялись.

Новых тестов, сборок, подключений агента или вызовов игровых функций
в этом уточнении нет. После пользовательского создания матча следует
read-only квалификация фактического host-сеанса. Проверка собственного хоста
будет отдельной от проверки удалённого клиента; наличие прав администратора
само по себе не подтверждает поддержку нужных серверных игровых механизмов.
