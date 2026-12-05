# Внутренний автопилот FPV — 2026-11-01

Вкладка «Автопилот дрона»: взять управление FPV-дроном, выбрать ник противника,
задать скорость 5–40 м/с, нажать «Лететь к игроку», закрыть меню. Остановка F9
или «Стоп / ручное управление». Список имён/противников/identity общий с Teleport.
Исходный Arma Aeris и его клавиатурный автопилот не изменены.

Меню/потеря фокуса приостанавливают силы; смена процесса/мира/управления отменяет
запрос. Смерть/смена команды/identity цели прекращают воздействие; краткий провал
снимка до500мс допускает ожидание без воздействия. Выбор и активный запрос не
сохраняются в config. Сохраняется лишь скорость. Старые режимы не переписаны.

## Механизм и пределы

Exact Build23452483/SHA
b9ccb018c5685fd35b31caa819cfc74e6264ed8cce9b63c4179cdaa71120f38e.
ReadProcessMemory подтвердил BP_Drone_FPV_C.ReceiveTick, граф6272bytes,
AddForce thunk0x38b1be0/virtual slot0x718/callsite0x38b1cf0 и реальную
SkeletalMesh implementationRVA68549072. RCX=body,RDX=vector pointer,R8=FName,
R9=acceleration bool. Live UFunction/flags/размеры/параметры/serials/vtable/native
prefixes квалифицируются заново. Профиль и санитизированное свидетельство:
profiles/evidence/23452483-drone-control.json.

Только два исходных AddForce собственного живого дрона внутри его Tick заменяются
одной рассчитанной acceleration и нулевым вторым вкладом. Буфер удерживается до
возврата native вызова; исходный vector и BoneName не меняются. Координаты,
linear velocity и collision не записываются. Вращение — штатный
SetPhysicsAngularVelocityInDegrees. Остановка нейтрализует собственную угловую
команду на следующем квалифицированном Tick; старые объекты не трогаются.
Detach ждёт окончания scope и восстановления либо доказанного истечения owner.

Контроллер читает GetPhysicsLinearVelocity, WorldSettings.WorldGravityZ через
PersistentLevel->Level.WorldSettings, скорость цели и настоящее демпфирование.
Есть ограниченный перехват, торможение, компенсация гравитации, engine sphere
sweeps корпуса вперёд/вбок/вверх. Закрытый веер даёт торможение, а не выдуманный
свободный путь. Цель игнорируется только в навигационном запросе; физическая
коллизия/детонация остаются игровыми. Это локальное избегание препятствий, не
обещание идеального глобального маршрута через любые здания. Слайдер скорости
не доказывает измеренную скорость. SmoothSync/пакеты/серверные правила/урон не
меняются. На Role2 воздействие возможно лишь при исходных локальных native силах;
их отсутствие не подменяется визуальным перемещением. Серверный приём и успешный
подлёт требуют отдельной игры.

Смысл API: [AddForce](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/UPrimitiveComponent/AddForce),
[SetPhysicsAngularVelocityInDegrees](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/UPrimitiveComponent/SetPhysicsAngularVelocityInDegre-).
Документация не заменяет прочитанную ABI установленного EXE.

## Реально выполненные проверки до упаковки

Рабочий каталог — корень Aeris-FPV.

- `python scripts/inspect_drone_control.py --pid 27972 --out build/drone-control-audit.json`
  exit0, read-only reflection/native code. Дополнительное чтение HitResult:
  Time4/Distance8/blocking173. Вывод одного отчёта сперва дал UnicodeEncodeError
  cp1251; исправлен JSON ensure_ascii, записи/вызовов игры не было.
- `python scripts/inspect_drone_control.py --pid 28712 --out build/drone-control-current.json`
  exit0: та же implementation на BP_Kamikaze_C, FrontierVillageMap, soldierRole2.
  Пользователь сообщил о матче с другом для проверки. Новый полёт не запускался.
- `node --check agent/runtime.js`, `node --check agent/drone_guidance.js` exit0.
- `node tests/agent_tests.js` exit0/151; `node tests/survival_tests.js` exit0/31.
- `node tests/drone_tests.js` exit0:33проверки guidance/runtime scope/identity/
  pause/stop/obstacles плюс3150finite-step проверок численной модели30/60/120Hz.
  Это изолированная модель, не UE gameplay или сетевое доказательство.
- `.\build.ps1 -BuildDirectory build\drone-autopilot` три прогона exit0/11из11
  CTest:5.92с,5.41с,5.83с после последовательных дополнений. Последний core103,
  adapter65,teleport/session56,focus21,agent151,survival31,drone3183.
  Windows/D3D11 renderer:7вкладок,63pixel-identical состояний,21cached switches,
  4новых autopilot input checks. Исправлен прежний hardcoded pages6->7 в report.
  PNG menu-6.png просмотрен локально; все элементы видимы.
- Native ABI regression реально инъецировал hook в собственный child process:
  vector pointer/FName/bool дал100/200/980/true, сохранил FName и входной7/8/9,
  после detach восстановил7/8/9/false. Это не вызовы физики игры.
- `Start-Process -FilePath build\drone-autopilot\Release\AerisFPV.exe -ArgumentList @('--probe','3','--root','build\drone-autopilot-probe') -WorkingDirectory <repo> -WindowStyle Hidden -PassThru -Wait`
  exit0/138valid1invalid/27functions/PID28712. В тот момент вне матча:
  gameplayfalse/localteam-1/drone.readyfalse. Не считается игровым полётом.

Godot/OpenGL Project Echo не относятся к этому самостоятельному Windows/D3D11
проекту. GUI automation не использовалась. Начальное дерево было чистым;
история документов сохранена. Сырые адреса/ники/дампы остаются в ignored build/.
Упаковка и игровой результат будут записаны после выполнения.

## Первая выдача и блокировка клиента

Чистая `.\build.ps1 -BuildDirectory build\drone-autopilot -Package` exit0/11из11,
5.77с, source92bf3db1cd0d. EXE SHA552595FD7D34BD3AD07C4DFF1F721341D71D3632A397DC986A10ED2821F9D69A.
Releaseprobe3 exit0/120valid1invalid/ready/27functions/Role2. Штатный helper
`python work/finish_old_aeris.py --pid 29640 --build 0.2.9-887446532c83`
сначала exit1/movement_mode3, ничего не завершал; повтор приmode1 exit0.
Запущен92bf release --verbose без--pid, AerisPID15032. Новый агент реально сообщил
native drone_capability.readytrue; активный полёт ещё не запускался.

Пользователь сообщил, что в управлении дроном кнопка выключена. В текущем
remote-сеансе read-only выявил WorldGravityZ=-980 иbWorldGravitySet=0.
Reflection flags: WorldGravityZ содержит CPF_Net0x20, флаг кэша не содержит0x20.
Старый guard неправильно требовал transientlazy-cacheflag клиента. Он удалён;
реальный replicatedgravity, конечность/диапазон/WorldSettings identity остаются.
Добавлена регрессия adapter; actual-agent fixture теперь тоже использует flag0.
Также F9 добавлен в UI polling, чтобы отменялся сам continuousrequest, а не только
останавливался текущий native scope. Пересборка/выдача исправления ещё впереди.

## Зависание: наблюдён CameraCullCollision

Исправление7d50395701e2 упаковано `.\build.ps1 -BuildDirectory build\drone-autopilot -Package`:
exit0/11из11/5.85с,adapter66; EXE SHA75FD757796784E6C194B45C31CA399B469697779B9C6B5B8B2DFC3238F35B354.
Native capability и live drone_control.readytrue реально наблюдены. В серии
13:59:06–13:59:11UTC было387Ticks/774forces и range82->6м, но это не успешный
контакт: пользователь сообщил о зависании. Поздние серии действительно показывают
«свободный путь не найден» и почти неизменную дистанцию. Старое уменьшение range
не доказывает собственного подлёта отдельно от движения цели.

`python work/observe_drone_navigation.py --pid 28712 --seconds 60` exit0, без записей.
Следующий180sec observer exit0/256nav records: первые4 показанные контакта —
SphereComponent.CameraCullCollision уBP_TakeOff_Blackbirds_C,flags3/Distance0.
Навигационная сфера видела начальное перекрытие служебного компонента во всех
показанных направлениях. Исходный raw JSON перезаписан следующим пустым observer;
не утверждается, что все256контактов имели тот же component. Сохранились tooloutput
первых4 и count. Один observer был привязан к старомуPC и не пережил переход;
следующий динамический не поймал новой серии. Все bounded observers отсоединены.
Observer не менял args/results, не вызывал игровые APIs и не подавал ввод.

Игра перезапустилась. `inspect_drone_control.py --pid 28712 ...` exit1/WinError299;
CIM выявил доступный27556 и второй недоступный9884, оба Shipping-name. СтарыйPID
не переносился. `python scripts/inspect_drone_control.py --pid 27556 --out build/drone-box-trace-audit.json`
exit0/229functions: реальная ABI BoxTraceSingle433bytes/15params, профиль закреплён.
По прямому запросу пользователя перезапущена пока прежняя7d: проверенный private
lifecycleWM_APP завершилAeris28988 только после доказанного выхода старой28712;
запущена7d --pid27556 --verbose, Aeris32432.14:23:21UTC ready/gameplaytrue,
rendererdevice_errors0. Pin нужен из-за неоднозначности двух процессов; их не убивали.

Новый кандидат заменяет навигационный object-query сферой на BoxTraceSingle по
Visibility: реальные world AABB extents тела, zero orientation. В отличие от
all-object query этот API использует blocking response канала. Собственный оператор
и подтверждённые owned payloads игнорируются только в navigation queries; настоящая
физическая коллизия не меняется. Добавлены telemetry фактической позиции/скорости
корпуса и цели/acceleration/route/hit ids, чтобы range больше не подменял движение.
Страница теперь обновляет список/готовность/status каждуюсекунду без вмешательства
в drag. `node tests/drone_tests.js` exit0/3187(37assertions+3150steps), agent151 и
survival31 exit0; build.ps1 build/drone-autopilot exit0/11из11/5.78с до последнего
расширения telemetry. Чистая новая упаковка и игровой результат ещё впереди.

Семантика blocking-query сверена с
[официальной BoxTraceSingle](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UKismetSystemLibrary/BoxTraceSingle).
Это не доказательство успешного полёта нового кандидата. Следующий исходный запрос
остаётся исправление смещения ESP у друга при повороте: после остановки камеры
подписи сходятся; причина времени вывода ещё не установлена.

## Доставлен f597 и подлёт принят

`.\build.ps1 -BuildDirectory build\drone-autopilot -Package` exit0/11из11/5.56с,
sourcef5975301c71b, EXE SHA CA8BBCE693F9F4715905675CC06868598F8E5C7EBD0468BBD5F1F3AC664F21CC.
Предыдущий7d/Aeris32432 штатно закрыт privateWM_APP приFlyintentfalse через
проверенныйendpoint; productionstop handshake отвечает за angularneutral, не было
forcedkill/GUI/gameinput. f597 запущен --pid27556 --verbose, Aeris28920.
Реальный новыйагент сообщилdrone_capabilitytrue и выдавал bodyposition/velocity,
requestedacceleration и tracecontacts. В позднем blockedfan component145918/
serial88025 прочитан какVehicleMesh уBP_UAZ3151_C; APIscollisiongetters не вызывались.
Пользователь после новой проверки ответил «Летит и подлетает к цели». Это приёмка
подлёта в проверенном матче с другом; kill/все препятствия/все сети не объявлены
проверенными. Следующий запрос ESP выполняется отдельно от принятого agent path.
