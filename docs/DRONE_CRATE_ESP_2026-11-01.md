# Рамки ящиков с дронами — 2026-11-01

По запросу пользователя добавлена только ESP-категория. Автопилот пользователь
подтвердил работающим; agent/runtime.js, agent/drone_guidance.js, bridge,
Silent Aim/Teleport/физика/серверные правила не изменены. Дерево вначале чистое,
HEAD faeddae40616182c1397e8784c0476f06ebfa2d2. Запущенная программа на рабочем
столе в этом задании не заменяется, игра не закрывается.

ВХ → Элементы → «Ящики с дронами». По умолчанию выключено; настройка сохраняется.
Рамка нейтральная золотистая, форма следует обычному/угловому стилю ВХ.
Дальность общая с ESP; дистанция под рамкой подчиняется переключателю Distance.
Показ ящиков независим от рамок солдат/дронов и переключателя союзников.
Пустые/скрытые/истёкшие/за камерой/вне дальности не рисуются.

## Идентификация и геометрия

Свежий CIM показал доступную игру23876, недоступный orphan9884 и старый Aeris30192.
Никакие PID из предыдущего задания не переносились. SessionReader23876 проверил
точный EXE SHA b9ccb018c5685fd35b31caa819cfc74e6264ed8cce9b63c4179cdaa71120f38e.
Аудит только ReadProcessMemory: без инъекции, nativeAPI, игрового ввода и записей.

Reflection подтвердил BP_Pickup_Drone_C → BP_Pickup_Item_C → BP_Pickup_Base_C;
StaticMesh912/Count944/MaxCount960/bCanPickup964. В StaticMesh находится настоящий
owned StaticMeshComponent с world bounds из уже квалифицированного native
GetComponentBounds contract (origin264/extent288/radius312). Pickup_Item.Mesh1112
содержит StaticMesh asset — его байты нельзя читать как компонентную геометрию.
У всех трёх наблюдённых типов asset корпуса S_FPV_Box_Opened. Новых gameAPI вызовов
или записей не добавлено. Evidence: profiles/evidence/23452483-drone-crates.json.

Первое чтение включало4BP_FPVBox_IEDW1_C. Дополнительное чтение нашло также22
BP_Pickup_FPV_PG7VS_C и5BP_Pickup_Striker_VOG17M_C. Это число акторов в одном
снимке, не фиксированное правило карты. A–E — пять обозначений точек; связь
«ровно один ящик на каждую точку» не установлена. Код не ограничен4/5ящиками
и не рисует выдуманные маркеры на A–E: принимает все живые подтипы pickup drone.

bCanPickup иногда0приCount3/Max3 и видимом ящике, поэтому этот interaction flag
не используется как фильтр существования. Скрываются Count<=0, invalidCount,
actor hidden, invisible/hidden mesh. Identity/serial/type/owner/level-world и
геометрия проверяются до/после чтения. Геометрия читается только при включённом
переключателе; отключённая категория не добавляет полное чтение всех мешей.

Ящики хранятся в отдельном Snapshot::drone_crates, а не Entity. Они не входят
в targets агента/Teleport/автопилота и не получают скелеты/команду/ники игрока.
В src/main.cpp изменена только передача display-флага в acquisition sample.
Существующие age/focus/session guards и оба backend вывода оставлены.

## Проверки в этом задании

Из корня репозитория:

- Read-only audit SessionReader23876: exit0; live class/field/mesh/count/bounds
  подтверждены. Raw промежуточные данные в ignored work/, evidence без адресов.
- `.\build.ps1 -BuildDirectory build\drone-crate-esp`: первый build exit1
  из-за LONG/int в новом layout расчёте; исправлен явный тип координаты.
- Та же команда: exit1,15/16CTest/9.05с; windows_renderer реально выявил выход
  нижней строки ESP за безопасную границу приUI140%. Layout исправлен с запасом
  снизу; проверка видимости не ослаблялась.
- Та же команда после layout fix: exit0,16/16CTest/11.50с. Adapter: настоящие
  read-only self-memory случаи count/hidden/owner/world/mesh/serial/bounds/type;
  Core: рамки/цвет/стиль/дальность/freshness/config и отсутствие aim target;
  renderer: настоящий переключатель/hit rectangle и pixel-identical patches.
  D3D11/DComp/layered/native ABI и все старые тесты сохранены.
- Поздний opt-in флаг acquisition ещё будет проверен финальным clean build;
  результат будет записан ниже. Исторические тесты не выдаются за этот прогон.

Финальный read-only probe и source handoff будут добавлены после выполнения.
Видимость новых рамок в реальном игровом экране пользователь пока не принимал.
GUI/Computer Use/игровые вводы/активные движения не выполнялись.

## Финальная проверка исходников

Функциональный checkpoint dcc223b636da, чистое дерево.
`.\build.ps1 -BuildDirectory build\drone-crate-esp` на чистом checkpoint: exit0,
16/16CTest/11.05с, включая Windows/D3D11 renderer и native ABI/11212guidancechecks.
Новая карта menu-1.png из renderer fixture просмотрена как локальный PNG:
«Ящики с дронами» и нижние строки читаемы/видимы. GUI automation не применялась.

FreshCIM перед probe подтвердил game23876/недоступный9884 и старыйAeris30192.
Два запуска нового EXE только в probe mode (без игровой инъекции/эффектов):
- `build/drone-crate-esp/Release/AerisFPV.exe --probe 3 --root build/crate-probe-on`
  с isolatedconfig schema1/esp_drone_cratestrue: exit0,ready,67valid1invalid,
  gameplaytrue,31drone_crates,5objectives. Включение прочитало реальные
  identity-qualified меши; acquisition5.7653мс последнего сэмпла не benchmark.
- `build/drone-crate-esp/Release/AerisFPV.exe --probe 1 --root build/crate-probe-off`
  с false: exit0,ready,1valid1invalid,0drone_crates,5objectives. Startup discovery
  заняло большую часть короткого probe; не выдавать1sample за длительный прогон.

Таким образом именно в этом снимке пять точек и31ящик различных типов.
Это не фиксированное правило карты. Код не ограничивает число рамок числом точек.
На чужом ПК/в игровом экране новые рамки ещё не принимались. Текущий Desktop EXE
c75/Aeris30192 не менялся: пользователь запросил добавление в исходники и передачу
Codex друга. Rawlogs/дампы/config из текущей игры в source archive не включаются.
Полные проверенные результаты: evidence/drone-crate-esp-checks-20261101.json.
