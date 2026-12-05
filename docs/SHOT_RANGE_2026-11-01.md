# Нормальная трасса Silent Aim до500м —2026-11-01

Пользователь подтвердил дроны/попадания в f4d94a109154, затем явно попросил
реально работающий Silent Aim на500м. В текущем remote-сеансе собственный АК-12
имел TraceMaxDistance10000см. Изменения ниже — новый кандидат; его урон на500м
ещё не принят пользователем и не измерен на сервере.

## Исследование и изменение

ReadProcessMemory/hash-pinned GUObject/FProperty/bytecode audit подтвердил
GA_WeaponFire_C.TraceMaxDistance FloatProperty offset1168,size4. В настоящем
ExecuteUbergraph_GA_WeaponFire7007bytes два прямых указателя на это поле в
script offsets2430/2934. Граф строит реальные camera/muzzle world traces,
получает FHitResult и передаёт в ProcessCombatHit/EffectSpecToTarget. Обнаружение
указателей не выдаётся за полное доказательство всех ветвей bytecode или
проверок удалённого сервера. Свидетельство profiles/evidence/23452483-shot-range.json.

Новый путь на время синхронного собственного графа ставит TraceMaxDistance
равным выбранной максимальной дальности Silent, не более500м. Работает для
обычных целей и дронов при включённом Silent без «Сквозь препятствия». Перед
записью проверяются живые ability/weapon/class identities, Actor.Owner,
текущий контекст/фокус, принадлежность поля классу и обе ссылки в графе.
Чужие предметы не меняются. Вложенные Trace держат общую область; оригинальное
значение восстанавливается после последнего возврата. Самостоятельно
изменённое движком значение не перезаписывается; прежняя native дальность
выше выбранной не урезается. Снятие агента ждёт выхода активного графа.

Меняются реальные входные данные игрового графа, который сам вычисляет end
обеих трасс. HitResult, результат коллизии, здоровье, урон и серверные RPC
не подделываются. Обычные препятствия продолжают обрабатываться движком.
Старый host-прострел сохраняет отдельный путь без этого range scope.

Внутри области временные пассивные hooks двух проверенных native traces
записывают фактическую длину camera/muzzle луча. После дальнего выбора агент
в течение3сек читает тот же живой target/HealthSet; снижение помечает как
host_health либо replicated_client_health. У последнего явно указан предел:
временное наблюдение не доказывает, что именно этот выстрел был единственной
причиной урона. Исчезновение объекта не выдаётся за kill. Реальное принятие
дальнего выстрела удалённым сервером проверяется отдельно.

## Выполненные проверки

`node --check agent/runtime.js` exit0. Старые agent137/survival31 прошли до
добавления новых fixtures. Первый новый дальний drone test не прошёл: исходная
модель уже имела500м baseline, поэтому области временной замены не возникало.
Для нового сценария явно установлена измеренная у АК-12 исходная100м, старые
проверки не убраны. Повтор `node tests/agent_tests.js` exit0/151.
`node tests/survival_tests.js` exit0/31.

Новые14проверок исполняют настоящий runtime.js в изолированной модели:
обычный солдат ровно500м/дрон300м, native100->500->100, вложенные вызовы,
пассивный observer без изменения луча/хита, ожидание cleanup при stop,
replicated-health метка, изменившееся поле/чужой weapon, короткий фильтр,
исходная дальность700м, независимое изменение движком. Это не серверный тест.

`.\build.ps1 -BuildDirectory build\shot-range` exit0,10/10CTest,6.41с:
core103/adapter60/session43/focus21/agent151/survival31, Windows/D3D11 renderer,
native ABI на своём дочернем процессе, startup без инструментирования.
Godot/Project Echo не применяется к данному Windows C++/UE проекту.

Чистая упаковка, штатная замена f4d94a109154 и пользовательская стрельба
в текущем remote-матче ещё предстоят. Не объявлять500м подтверждёнными по
одной лишь строке range_scope_applied/локальному вращению.


## Чистый пакет и пользовательский результат

`.\build.ps1 -BuildDirectory build\shot-range -Package` exit0,10/10CTest,
5.65с;151agent/31survival и остальные полные проверки включены.
Source `887446532c8369602cbfb21fffc19fb68cd7dcc8` (точное значение в manifest),
пакет `dist/AerisFPV-0.2.9-887446532c83/AerisFPV.exe`, SHA256
`1186C2DF39EDBDCF24D0C1CD2E3DDE7942C5A89099AAA0F886A0F9BF194DEDCB`
совпал с manifest. Полный source_revision нужно брать из manifest; короткий
префикс887446532c83 обозначает именно построенный функциональный checkpoint.

Release `Start-Process -FilePath <package>/AerisFPV.exe -ArgumentList @('--pid','25940','--probe','3','--root','build\range-release-probe') -WorkingDirectory <repo> -WindowStyle Hidden -PassThru -Wait`
exit0,120valid/1invalid,ready,4дрона,21functions,Role2remote. Старыйf4доставленный
PID2140 завершён `python work\finish_old_aeris.py --pid 2140 --build 0.2.9-f4d94a109154`
exit0 через нормальный private lifecycle IPC при ground/Flyoff; без game input,
активации/GUI automation/kill. Новый release запущен `Start-Process -FilePath <package>/AerisFPV.exe -ArgumentList @('--pid','25940','--verbose') -WorkingDirectory <repo> -WindowStyle Hidden -PassThru`, AerisPID21692.

Нормальный агент реально квалифицировал range_ready и записал native aim rays
500м; muzzle rays кончаются на настоящем ближайшем контакте и поэтому бывают
короче. Scoped параметр восстанавливается после графа, active0 в сохранённом
снимке. Ошибок agent/script/attach/renderer и range_restore_abandoned в этой серии0.

Пассивный `python work\observe_range_replication.py --pid 25940 --seconds 60`
exit0,observer_ready и20настоящих native FPVHealthSet.OnRep_Health callbacks.
Native ABI исследован read-only: execRVA88045136,flags4719617,1param/16bytes,
проверенный native prefix и текущий FFrame.Node. Observer не меняет аргументы,
результаты, память игры и не вызывает game API. Объекты здоровья связываются с
живым владельцем/корпусом/healthset; события на тех же целях сопоставлены с
журналом направления/health. Это дополнительный сигнал real health replication,
не исключительная причинность конкретного выстрела в матче с другими игроками.
Observer завершился и отсоединился; новые постоянные hooks репликации не добавлены.

Пользователь ответил «Да, дальние попадания работают», а на просьбу проверить
край400–500м уточнил, что проверил только больше100м и считает, что дальше
должно работать. Поэтому результат фиксируется точно: реальная500м трасса
построена, увеличение дальности за100м и попадания приняты пользователем;
выбор/health уменьшение в записанной серии достигли примерно185.54м. Урон ровно
на500м отдельно не проверялся и не объявляется доказанным. Новая функция уже
подключена; повторного запроса теста пользователю не отправлялось.
Санитизированная серия — docs/evidence/shot-range-runtime-20261101.json.

После чистого release менялась только документация. Предыдущие сведения о
native100м описывают оригинальный/восстановленный параметр вне этого scoped пути.
