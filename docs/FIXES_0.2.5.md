# 0.2.5 — исправление регрессии фокуса 0.2.4

Проверка пользователя0.2.4-fbb5fcee6547 **не прошла**: после Teleport появлялся
Codex, а перемещение не выполнялось. Runtime подтвердил запросы1–6:
physical_input_released=true, foreground_is_game=false, keyboard_focus=false,
mouse_capture=false, затем teleport_cancelled(game_focus_or_context_unavailable).
Прошедшие8/8 CTest не доказывали реального foreground UE; ошибка не скрыта.

**Результат последующей проверки: 0.2.5 также не прошла.**
Ранее причиной был назван порядок hide/SetForeground. Это было гипотезой,
а не установленной причиной; прежняя формулировка была слишком уверенной.
Возврат порядка0.2.3 не решил проблему. Трасса настоящего пользовательского
клика в0.2.5 показывает ShowWindow(menu,SW_HIDE) → foreground=null,
затем SetForegroundWindow(game) возвращает0 и foreground становится Codex.
Подробности и исправление — FIXES_0.2.6.md. Успешные автоматические проверки
0.2.5 не подтвердили реальную передачу фокуса.

Сохраняются ожидание физического отпускания из исходного Aeris и передача
разового TP только после закрытия/возврата фокуса. Никакие клики игре не
эмулируются. Настоящий игровой результат нового порядка требует проверки пользователя.

Наблюдатели Character.ClientMoveResponsePacked/ClientAdjustPosition/
ClientVeryShortAdjustPosition и их строгая квалификация из0.2.4 сохранены.
Они только наблюдают; не блокируют и не изменяют ответы. **Возврат позиции
не объявлен исправленным**. Локальный перенос0.2.3 и возврат на проверенном
стороннем сервере уже подтверждены runtime и пользователем.

Дополнительно read-only проверен альтернативный RPC SmoothSyncTeleportClientToServer.
В текущем сеансе компоненты SmoothSync найдены у транспорта, дронов, гранат и
spectator; у живого локального солдата такой компонент не найден. Поэтому
данный RPC не был перенесён на солдата по аналогии и не вызывался. Отрицательный
результат не доказывает невозможность всех серверных путей; разрешённый
авторитетный механизм для солдата пока не установлен. Контролируемый сервер
с авторитетной телеметрией остаётся следующим ресурсом для такого исследования.

## Выполненные проверки

Рабочий каталог верхней команды — корень Aeris-FPV, Windows x64 Release:
`.\build.ps1 -BuildDirectory build\focus-return -Package`.
Первый hotfix0.2.5-fcde6988ec78: exit0,8/8,
build/focus-return-hotfix.log. Последняя поставка после документации имеет
свой точный build/revision в verification/ и build-manifest.json.
Там же LastTest.log с абсолютными командами и рабочими каталогами CTest.

Сохранены core82, adapter35, teleport/session29, agent49, Windows renderer
6pages/57pixel states/18cached switches/5Teleport inputs плюс исходные native
window/input/close guards, own-child ABI и startup без game access.
Это не проверка игрового фокуса/серверного принятия.

Diff check для побайтно сохранённых CRLF Aeris файлов выполняется с
`git -c core.whitespace=blank-at-eol,blank-at-eof,space-before-tab,cr-at-eol diff --check`.
CR признаётся частью Windows EOL; реальные хвостовые пробелы по-прежнему проверяются.

## Следующая проверка

На0.2.5 один Teleport к игроку/точке, отпустить кнопку, сразу повернуть мышью
и пройти W/A/S/D. Передать: требуется ли дополнительный клик, попадает ли
foreground в другую программу, выполняется ли TP и возвращается ли позиция.
Журналы: menu_focus_return, teleport_released_after_focus, teleport_result,
teleport_movement_response, teleport_position_returned. Указать build ID,
время, собственное движение после переноса и сетевой режим.
