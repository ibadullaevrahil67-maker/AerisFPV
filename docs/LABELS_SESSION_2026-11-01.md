# Смена катки и подписи игроков —2026-11-01

Пользователь попросил сохранять включённые функции при новой катке и показывать
ники над противниками/союзниками в белом стиле дистанции. Для текущих операторов
дронов вместо ника выводится «СЫН ШЛЮХИ» увеличенным шрифтом.

## Причина и изменение

ContextPolicy::update явно выключал Fly/Speed/God/ammo при смене generation,
а Silent/through_obstacles — при смене world/controller/GameState. Теперь выбранные
переключатели сохраняются в том же процессе игры, включая смерть/возрождение и
новый матч. Начальный запуск, выход/смена процесса и ошибка агента разоружают их.
Временное отсутствие данных не считается подтверждённым новым персонажем.
Существующий Bridge завершает агент старой generation, а новый подключает только
после квалификации живого управляемого солдата. Проверки свежести, владения и
серверных полномочий сохранены. Одноразовые Teleport отменяются, не повторяются.
Это более позднее явное пожелание пользователя, заменяющее прежнее правило
сброса намерения на смене персонажа/матча; AGENTS.md дополнен этим исключением.

Ники идут из настоящего проверенного PlayerState.PlayerNamePrivate, отдельный
переключатель ESP «Ники игроков» сохраняется в конфигурации и включён по умолчанию.
Дистанция и ники независимы. Общий фильтр команды/show_allies/живого состояния/
дальности/свежих границ применяется до обоих видов текста. Пустой/невалидный UTF-8
не рисуется; управляющие символы убираются. Текст над верхней границей тела,
центрированный Segoe UI14, semibold, белый(.92,.96,.98) с чёрной обводкой, точно
как дистанция. Оператор —22px в том же стиле. Размер включён в ключ кеша DWrite.

Признак оператора не выводится из одного лишь отсутствия Pawn.PlayerState у тела:
живой PlayerState/CurPlayerState тела должен указывать через PawnPrivate на живой
подтип FPVDrone, а Pawn.PlayerState этого дрона должен указывать обратно. Индекс,
serial и обе ссылки перечитываются. При отсутствии связи остаётся обычный ник.

## Исследование живой игры

Команды из корня репозитория:

- `python scripts/inspect_labels.py --pid 25940 --out build/labels-live.json --samples 12 --interval 1` — exit0,12снимков с3–6 текущими drone-state-pawn связями в поздних снимках.
- `python scripts/inspect_labels.py --pid 25940 --out build/labels-confirm.json` — exit0;3 взаимные связи, настоящие BP_Kamikaze_C/BP_Striker_C, FPVDrone->Pawn; reflected PlayerState.PawnPrivate ObjectProperty800,size8.
- `python scripts/inspect_session.py --pid 25940 --out build/labels-network.json` — exit0,3снимка TrenchesWastelandMap,localRole2,ServerConnectionEIK,authorityGameMode=null,health100. Это remote-клиент, не хост.

Это ReadProcessMemory, без инъекции, вызовов игры, стрельбы, движения и GUI
автоматизации. Публичное санитизированное свидетельство:
`profiles/evidence/23452483-player-labels.json`; сырые ссылки/игроки не в Git.
Операторы обнаруживаются и в текущем remote-сеансе без доступа к чужому controller.

## Выполненные проверки

`.\build.ps1 -BuildDirectory build\labels-session`:
первый запуск exit1 до CTest — новое тестовое имя small конфликтовало с Windows
макросом, переименовано smallGlyphs; исправлено также предупреждение преобразования
байта в отрицательный char в UTF-8 fixture. Следующий запуск exit0,10/10CTest,
5.52с. Core94,adapter54,teleport/session41,focus21,agent127,survival31.
Windows/D3D11/DirectComposition renderer реально выполнен:61pixel-identical
состояние меню,18cached-tab переключений, проверка видимости/клика нового имени,
Unicode989непрозрачных пикселей14px и1986при22px, возврат к14px строго совпал
с исходными пикселями кеша; надпись не пересекла нижнюю границу своего якоря.
Native ABI fixture — собственный дочерний процесс; startup без инструментирования.

Добавлены проверки текущей/истёкшей/односторонней связи оператора, независимости
дистанции/ников, союзного фильтра, кириллицы, размера, управляющих символов,
переходов смерти/матча и сохранения выключенных пользователем режимов. Старые
проверки startup disarmed, авторитетного исполнения и неповтора Teleport сохранены.
Godot/Project Echo сюда не относятся: проект Windows C++/UE, renderer D3D11.

## Финальный пакет и проверка пользователя

`.\build.ps1 -BuildDirectory build\labels-session -Package` — exit0,
10/10CTest,5.12с, включая полный Windows/D3D11 renderer и native ABI/startup.
Source `9d1ff493d136992dcda5c12f54abdce8aed56761`, пакет
`dist/AerisFPV-0.2.9-9d1ff493d136/AerisFPV.exe`, SHA256
`A982262B15F2B8513B82302476A20F607740801FF6ED55D52662E1DCEAA7F76C`
совпал с build-manifest.json. Дальнейшие изменения только в документации.

Проверка именно чистого release:
`Start-Process -FilePath <package>/AerisFPV.exe -ArgumentList @('--pid','25940','--probe','3','--root','build\labels-live-probe') -WorkingDirectory <repo> -WindowStyle Hidden -PassThru -Wait`
— process exit0,143valid/1invalid,ready,21functions,9реальных имён,1оператор,
Role2/server_authority=false. PowerShell wrapper вернул1 только после последующего
Get-Process AerisFPV при отсутствии копий; сам probe не провалился.

Нормальный запуск `Start-Process -FilePath <package>/AerisFPV.exe -ArgumentList @('--pid','25940','--verbose') -WorkingDirectory <repo> -WindowStyle Hidden -PassThru`
— AerisPID9984,подтверждён путь именно пакета. На11:47:05.515UTC снимок ready,
10имён,6операторов;2128реально представленных кадров,device_errors0;
agent_error/renderer_error/script_error/attach_error0 в прочитанных журналах этой
сборки. Silent включил пользователь, остальные режимы хоста в этом снимке выключены.

Пользователь подтвердил подписи «Всё видно правильно». Новую катку ещё не проверял:
«потом проверю». Поэтому отображение принято пользователем, а сохранение режимов
на реальном переходе между матчами пока подтверждено только тестами состояния,
не игровой приёмкой. Санитизированные счётчики и границы вывода:
`docs/evidence/labels-session-runtime-20261101.json`.

Действия в игре/GUI от помощника не выполнялись. Результаты прежних host-функций
не перенесены на текущий remote-сеанс; сохранённый переключатель не обходит
проверку полномочий. PID относится к этому запуску, после рестарта его перечитывать.
