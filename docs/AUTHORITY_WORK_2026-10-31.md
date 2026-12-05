# Проверка серверного исполнения — промежуточная работа, 2026-10-31

Четыре функции **не объявляются исправленными**. Здесь реализованы проверка
серверных полномочий перед воздействием и наблюдение авторитетного здоровья.
Стабильность Fly/Speed/Teleport и реальный прострел требуют игровых испытаний.
Работа продолжена в исходном Aeris-FPV; оригинальный Aeris не изменялся.
Новой поставки вместо `0.2.9-7af71d6e83eb` нет.

## Что удалось установить сейчас

В PID4888 проверен прежний SHA-256 клиента
`b9ccb018c5685fd35b31caa819cfc74e6264ed8cce9b63c4179cdaa71120f38e`.
Три начальных снимка: CoastalSettlementMap, собственный BP_Character_MMC_C,
Role=3, BP_ConquestGameMode_C в World.AuthorityGameMode, NetDriverEIK,
ServerConnection=null, MovementMode=1, Health=100. Это подтверждает серверное
исполнение в процессе хоста, а не remote-client режим прежних наблюдений.

Поля NetDriver получены из живой цепочки FProperty с проверкой типов/размеров:
ServerConnection ObjectProperty offset240/size8;
ClientConnections ArrayProperty offset248/size16. Входящих соединений шесть.
Пользователь подтвердил: это посторонние игроки. В последующей read-only
выборке Health=64.21068572998047. Источник изменения здоровья не устанавливался.
Открытый матч не использован для активных экспериментов.

Чтение исходников подтверждает, что прежние TP, GetMaxSpeed и SetMovementMode
выполнялись только в процессе клиента, без согласованного серверного пути.
Для прежнего TP уже есть прямое наблюдение возврата физического root внутри
ClientMoveResponsePacked, см. DIAGNOSTIC_REVIEW_2026-10-31.md. Причина решения
сервера и причины каждого Speed/Fly-сброса этим не установлены заново.
Сетевой механизм коррекции документирован
[Epic](https://dev.epicgames.com/documentation/unreal-engine/understanding-networked-movement-in-the-character-movement-component-for-unreal-engine).
Это объяснение архитектуры; оно не заменяет наблюдения конкретной игры.

В реальном Kismet script обнаружены валидированные ссылки на функции:
GA_WeaponFire_C.ExecuteUbergraph_GA_WeaponFire (7007 bytes) содержит
AbilitySystemComponent.BP_ApplyGameplayEffectSpecToTarget на byte6069.
ProcessCombatHit (6327 bytes) отдельно рассчитывает контакт/результаты.
Ссылки на UFunction в байтах — не полный разбор потока исполнения и не
доказательство успешного применения gameplay effect.
Native FPV GetMaxSpeed исследован в точном EXE: есть отдельная ветвь возврата
нулевой скорости перед переходом в базовый CMC getter. Эта ветвь не обойдена:
её семантика не квалифицирована, произвольное снятие игрового запрета не делалось.

## Изменения кода

- Adapter читает Role и квалифицирует живой GameModeBase с serial в таблице
  объектов; требуются полномочия солдата и контроллера и взаимная possession.
  Новый признак server_authority выводится в diagnostic и передаётся агенту
  через точную identity GameMode.
- Агент заново проверяет полномочия непосредственно перед действием.
  Без них TP отклоняется до StopMovement/TeleportTo, Fly не включает режим,
  Speed не меняет native baseline, режим прострела не ставит trace hook и
  не переписывает попадание. Это устраняет выдачу локальной попытки за
  реализованный серверный путь, **но не реализует серверный backend для remote**.
- На квалифицированном хосте сохранены прежние штатные engine API и физика.
  Доказательства исправления самого полёта, повышенной скорости, посадки TP
  или регистрации урона из одной этой проверки полномочий не следуют.
- Обычный Silent Aim без прострела и ESP сохраняют прежние пути.
  UI явно сообщает о требовании серверного исполнения для четырёх функций.
- Для собственного obstacle-выстрела фиксируется здоровье настоящей цели
  до и после **внешнего** fire graph. Требуются identity цели/HealthSet и
  авторитетная роль цели; вложенный trace не выдаётся за завершение нанесения
  урона. Нулевое изменение здоровья так и записывается. Событие
  obstacle_authority_health_observed отделено от engine_damage и не является
  подтверждением удалённого клиента или единственной причины потери здоровья.
- Новый scripts/inspect_session.py выполняет только RPM, проверяет хеш,
  identity и согласованность снимка; NetDriver поля находит отражением.

Никакие коррекции сервера не подавлялись, RPC вручную не подделывались,
health/damage напрямую не записывались, world collision не отключалась.

## Реально выполненные проверки

Рабочий каталог — корень Aeris-FPV.

```powershell
python scripts/inspect_teleport.py --pid 4888 --out build/own-host-movement-initial.json --server-movement
```

exit0, 122808 валидных объектов в этой выборке, 67 reflected server movement
functions; существование метаданных не подтверждает разрешённую семантику RPC.

```powershell
node tests/agent_tests.js
```

Первый запуск после добавления наблюдателя exit1: передан frame вместо
frame.ability в проверку ownedFire. Исправлено в production-коде, проверки
не ослаблялись. Повтор exit0, **102** actual-agent checks в изолированной модели.
Добавлены remote-role/GameMode reuse guards, сохранение обычного Silent,
отклонение TP до engine call, вложенный damage graph и нулевой health delta.

```powershell
.\build.ps1 -BuildDirectory build\authority-fixes
```

exit0, MSVC Release, **9/9 CTest**, 0 failures, **4.93с**. Включены core83,
adapter44, teleport/session38, focus12, Windows/D3D11 renderer,
startup_without_instrumentation, native ABI own-child fixture, syntax и
agent102. Результаты: build/authority-fixes/test-results.xml,
Testing/Temporary/LastTest.log и renderer-check/renderer-report.json.
Это тесты кода/собственных fixtures, не доказательство игровых эффектов.

```powershell
python scripts/inspect_session.py --pid 4888 --out build/host-session-qualified.json
```

exit0, 3 согласованных read-only снимка: та же карта, Role3, живой GameMode,
ServerConnection=null, 6 входящих соединений, MovementMode1.

```powershell
.\build\authority-fixes\Release\AerisFPV.exe --probe 3 --root build\authority-fixes\live-probe
```

exit0, ready, gameplay=true, server_authority=true, PID4888,
139 valid samples/1 invalid, 14 qualified functions, 5 objectives.
Probe принудительно выключает все воздействия; новый агент не подключался.
Проверенная сборка в build: `0.2.9-333bc02c16af-dirty`.
Действующее приложение PID10076/старый dist-пакет не заменялось.

Дополнительно запускались PowerShell here-string с Python для начального
session snapshot, чтения Kismet references и disassembly точного EXE.
Начальная попытка runpy-аудита exit1 из-за отсутствующего scripts в sys.path;
после исправления команды exit0. Сырые файлы остаются в build, данные игроков
в Git не добавлены.

## Что осталось сделать

Для активных перемещений применяется правило AGENTS.md:
"Run movement experiments only in controlled environments". Пользователю
предложен закрытый собственный матч; на вопрос «зачем?» объяснены изоляция
измерений и отсутствие воздействия на посторонних. Создание закрытого матча
пока не подтверждено. Дальнейшие активные проверки не выполнялись.

После квалификации такого сеанса: сначала проверить существующий engine-path
на хосте для TP/Fly/Speed с измерением позиции, скорости, высоты и возвратов;
затем штатный выстрел по контролируемой цели за препятствием с реальным
изменением авторитетного здоровья. Для remote-клиента нужны отдельные
server-side интеграция и испытания; их наличия в текущем проекте не установлено.
Ни одна функция не объявлена доказанно невозможной.
