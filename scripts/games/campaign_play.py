"""Проверяемые игровые действия. Адресные пробы привязаны к конкретным нагрузкам."""
from campaign_guest import Observation
from campaign_evidence import milestone

BUDI = "d918c31aa8c7a23b223a64f53251983a9491b39d93916566d8a5a913f26f1832"
ALMAZ_RF = {
    "e2e0193a23656a4063d7966b912090bd553edf74f1bd2405ec9ef7a8cd48472c",
    "3ff4b12a3a213edfd11a076a375231bcb56ebe51b630aec4a06ec22a9c0eee52",
}
OCHKO = "74b00cb4caa7d4384d34a7f94d3f53c590f3f6ee316e45bb1079c7f8c2110ba5"
BURAN_UP = {
    "7fe73ea47dbf6e04c5287f71cd7eeef8fbef8408e99fb73eafc7d5bbf658867c",
    "3e67785e83523a4cee267d629e5587b8d4350a0b86f2fbe7eed57b392448f0fd",
    "95435f4c04c1466a5f4ffed40694cc61819d34cb5a86bd323eb415c683f4bc39",
    "471e61f6702042ffc007b7b408297108c546a6198a679c4bd185361654260e66",
}


def gate(g, pc, ms=12000):
    if g.regs()["pc"] != pc and not g.seek(pc, ms):
        raise Observation(f"Игра не дошла до ожидаемого состояния PC={pc:04X}h")


def action_to(g, key, pc, limit=2400):
    g.points(pc, *g.return_points)
    g.call("kbd_send", keys=[key], action="press")
    try:
        before = g.regs()["pc"]
        actual = g.advance(limit)
        g.keys.append(dict(key=key, action="hold_until_pc", from_pc=before,
                           target_pc=pc, actual_pc=actual, guest_ms_limit=limit))
    finally:
        g.call("kbd_send", keys=[key], action="release")
    if actual != pc:
        g.watch_exit(actual)
        raise Observation(f"{key}: ожидалось {pc:04X}h, остановка {actual:04X}h")


def budi(g):
    gate(g, 0x2a0, 30000)
    g.frame("title")
    milestone(g.result, "menu", frame="title", pc=0x2a0)
    g.points(0x3a1)
    g.key("space", 500, 0)
    gate(g, 0x3a1)
    start = g.regs()["hl"]
    g.frame("before")
    if start != 0x8852:
        raise Observation(f"BUDI2: начальная клетка {start:04X}h")
    milestone(g.result, "level", frame="before", pc=0x3a1, start_cell=start)
    action_to(g, "right", 0x485)
    g.points()
    gate(g, 0x3a1)
    moved = g.regs()["hl"]
    brick = moved - 28 + 1
    neighbor = g.read(moved-28, 2)
    if moved != start+28 or neighbor != b"\x00\x09":
        raise Observation(f"BUDI2: позиция {moved:04X}h, сосед и кирпич {neighbor.hex()}")
    g.frame("moved")
    action_to(g, "space", 0x5fb)
    hole = g.read(brick, 1)[0]
    if hole != 0x48:
        raise Observation(f"BUDI2: код выкопанного кирпича {hole:02X}h")
    g.points()
    gate(g, 0x3a1)
    g.result.update(input="verified", playable="verified",
                    action_proof=dict(start_cell=start, moved_cell=moved, brick_address=brick,
                                      before=9, after=hole, hole_timer=g.read(0x8d00,5).hex()))
    g.frame("after")
    milestone(g.result, "action", frame="after", **g.result["action_proof"])


def almaz(g):
    gate(g, 0x38, 45000)
    g.frame("before")
    def player():
        return [0x81c0+i for i,x in enumerate(g.read(0x81c0,32)) if x & 15 == 9]
    start = player()
    if start != [0x81c1]:
        raise Observation(f"Алмаз-2: игрок не найден в начальной клетке, найдено {start}")
    milestone(g.result, "level", frame="before", pc=0x38, start_cell=start[0])
    g.points(0x38)
    g.call("kbd_send", keys=["right"], action="press")
    try:
        for ticks in range(1,13):
            g.advance(1100)
            if player() != start:
                break
    finally:
        g.call("kbd_send", keys=["right"], action="release")
    after = player()
    g.keys.append(dict(key="right", action="hold_game_loops", pc=0x38, loops=ticks))
    if len(after) != 1 or not start[0] < after[0] <= start[0]+4:
        raise Observation(f"Алмаз-2: после удержания вправо игрок в {after}")
    g.result.update(input="verified", playable="verified",
                    action_proof=dict(start_cell=start[0], moved_cell=after[0], tile=9))
    g.frame("after")
    milestone(g.result, "action", frame="after", **g.result["action_proof"])


def ochko(g):
    def prompt(name):
        gate(g, 0x485, 18000)
        pos = int.from_bytes(g.read(0x237,2), "little")
        g.result.setdefault("basic_inputs", []).append(pos)
        g.frame(name)
        return pos
    # Интерпретатор сохраняет ссылку на текущий оператор INPUT. Все три
    # запроса имеют разные адреса, повтор первого запроса не считается ставкой.
    def answer(value):
        for key in value:
            gate(g, 0xc1b5)
            action_to(g, key, 0x488)
            gate(g, 0x485)
        gate(g, 0xc1b5)
        action_to(g, "enter", 0x7d7)
        if g.read(0x1cf,len(value)) != value.encode("ascii"):
            raise Observation("В буфере BASIC другой ответ")
    first = prompt("title")
    if first == 0x23e5:
        milestone(g.result, "menu", frame="title", input_statement=first)
    answer("1")
    second = prompt("bank")
    if (first,second) != (0x23e5,0x2434):
        raise Observation("После числа игроков BASIC остался у первого INPUT")
    answer("100")
    third = prompt("before")
    if third != 0x2547:
        raise Observation("BASIC не дошёл до отдельного запроса ставки")
    milestone(g.result, "level", frame="before", input_statement=third)
    answer("10")
    g.points()
    g.advance(500)
    g.frame("after")
    fourth = prompt("dealt")
    if fourth in (first, second, third):
        raise Observation("Приём ставки требует проверки по кадру раздачи")
    g.result.update(input="verified", playable="verified",
                    action_proof=dict(players=1, bank=100, bet=10, input_statements=[first,second,third,fourth]))
    milestone(g.result, "action", frame="dealt", **g.result["action_proof"])


def buran_ramfos(g):
    g.points()
    g.advance(18000)
    g.frame("title")
    for key in ("0", "1"):
        g.key(key, 500, 1700)
    g.advance(2000)
    g.frame("before")
    g.advance(160)
    g.frame("idle")
    before = g.read(0x8808, 1)[0]
    action_to(g, "up", 0x0431, 600)
    if before == 0:
        milestone(g.result, "level", frame="before", pc=0x0431, rocket_counter=before)
    g.call("debug_step", mode="into")
    after = g.read(0x8808, 1)[0]
    g.points()
    g.advance(160)
    g.frame("after")
    if (before, after) != (0, 1):
        raise Observation("На первом поле не подтверждён счётчик пуска ракеты по 8808h")
    g.result.update(playable="verified", input="verified", action_proof={
        "game_object": "Ракета Бурана", "address": 0x8808, "pc": 0x0431, "before": before, "after": after})
    milestone(g.result, "action", frame="after", **g.result["action_proof"])


def play(g, record, card):
    h = record["payload_sha256"]
    g.points(*g.return_points)
    if g.watch_exit(g.sample_audio("opening", 480)):
        g.frame("before")
        return
    known_budi2 = record["file"].endswith(("/Budi2-std.exe", "/Budi2-std-fff8.exe")) and g.read(0x3a1,5)==bytes.fromhex("cd1bc8fe20")
    if (h == BUDI or known_budi2) and g.profile in ("MON","STD"):
        budi(g)
    elif h in ALMAZ_RF and g.profile in ("RF", "MXRF"):
        almaz(g)
    elif h == OCHKO and g.profile in ("MON", "STD"):
        ochko(g)
    elif h in BURAN_UP and g.profile in ("RF", "MXRF") and card and card["start_keys"] == ["0", "1"]:
        buran_ramfos(g)
    else:
        if g.watch_exit(g.advance(2400)):
            g.frame("before")
            return
        title = g.frame("title")
        # Распаковщики и музыкальные заставки иногда оставляют команду NC
        # либо одноцветный экран на несколько секунд. Фиксируем дополнительное
        # ожидание по состоянию кадра, прежде чем пробовать игровые клавиши.
        for ms in (5500,12000):
            if title["colors"]>1 and title["rgb_sha256"]!=g.result["frames"]["command"]["rgb_sha256"]:
                break
            if g.watch_exit(g.advance(ms)):
                return
            title = g.frame("wait-"+str(ms))
        start = card["start_keys"] if card else []
        for key in start:
            if g.watch_exit(g.key(key)):
                return
        if g.watch_exit(g.advance(800)):
            return
        g.frame("before")
        # Контрольное окно той же длительности выявляет самостоятельную анимацию.
        if g.watch_exit(g.advance(300)):
            return
        g.frame("idle")
        for key in (card["action_keys"] if card else ["space", "enter", "1", "right"]):
            if g.watch_exit(g.key(key, 180, 120)):
                return
            if not card and key!="right":
                g.frame("probe-"+key)
        g.frame("after")
        g.result["input"] = "needs_review"
        g.result["obstacle"] = (card["expect"] if card else
            "Назначения клавиш не установлены. Сохранены кадры покоя и пробы Space, Enter, 1, Right.")
    g.points(*g.return_points)
    if g.watch_exit(g.sample_audio("level", 480)):
        return
    g.integrity("playing")
    for key in (card["exit_keys"] if card else ["clear"]):
        if h in ALMAZ_RF and g.profile in ("RF", "MXRF"):
            address = 0xf800 if g.profile == "RF" else 0xc000
            action_to(g, key, address, 5000)
            g.watch_exit(address)
            break
        if g.watch_exit(g.key(key, 400, 300)):
            break
    if not g.exit_seen:
        g.watch_exit(g.advance(700))
    if not g.exit_seen:
        milestone(g.result, "exit", observed=False, frame="exit-observation")
    g.frame("exit-observation")
