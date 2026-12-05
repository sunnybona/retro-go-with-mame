#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
verify_save.py —— 按引擎 PAL_LoadGame 的读法回读 .rpg 存档，打印人类可读报告并做一致性检查

用法：
    python verify_save.py 1.rpg

校验依据：sdlpal/global.c 的 PAL_LoadGame_Common / PAL_SaveGame_Common（fIsWIN95 -> SAVEDGAME_WIN）。
所有字段 16 位小端、结构体无填充。
"""

import os
import struct
import sys

MAX_PLAYER_ROLES = 6
MAX_PLAYABLE = 5
MAX_SCENES = 300
MAX_OBJECTS = 600
MAX_EVENT_OBJECTS = 5500
MAX_MAGICS = 32

O_SAVED_TIMES, O_VIEW_X, O_VIEW_Y = 0, 2, 4
O_PARTY_MEMBER, O_NUM_SCENE = 6, 8
O_PALETTE, O_PARTY_DIR = 10, 12
O_MUSIC, O_BATTLE_MUSIC, O_BATTLE_FIELD = 14, 16, 18
O_SCREEN_WAVE, O_BATTLE_SPEED = 20, 22
O_COLLECT, O_LAYER, O_CHASE_RANGE, O_CHASE_CYCLES, O_FOLLOWER = 24, 26, 28, 30, 32
O_CASH = 40
O_PARTY, O_TRAIL, O_EXP, O_ROLES = 44, 94, 124, 508
O_POISON, O_INVENTORY, O_SCENE = 1408, 1728, 3264
COMMON_SIZE, OBJECT_SIZE, EVENT_SIZE = 5664, 14, 32
O_OBJECTS = COMMON_SIZE
O_EVENTS = COMMON_SIZE + MAX_OBJECTS * OBJECT_SIZE
WIN_SIZE = O_EVENTS + MAX_EVENT_OBJECTS * EVENT_SIZE

R_SPRITE_BATTLE, R_SPRITE, R_NAME, R_ATTACK_ALL = 12, 24, 36, 48
R_LEVEL, R_MAXHP, R_MAXMP, R_HP, R_MP = 72, 84, 96, 108, 120
R_EQUIP, R_ATTACK, R_MAGIC_POWER = 132, 204, 216
R_DEFENSE, R_DEXTERITY, R_FLEE = 228, 240, 252
R_POISON_RES, R_ELEM_RES, R_MAGIC, R_DEATH_SOUND = 264, 276, 384, 816

EXP_FIELDS = ["Primary", "Health", "Magic", "Attack", "MagicPower", "Defense", "Dexterity", "Flee"]
ROLE_NAMES = {0: "李逍遥", 1: "赵灵儿", 2: "林月如", 3: "阿奴", 4: "巫后", 5: "(6号)"}

MAGIC_KNOWN = {
    # 常用仙术 ID -> 名称（用于人工核对，未知 ID 直接显示数字）
    298: "御剑术?", 299: "天师符?", 300: "五雷咒?", 310: "万剑诀?", 311: "天剑?",
    313: "观音咒", 314: "冰心诀", 317: "回梦", 318: "玄冰咒", 319: "五气朝元",
    322: "净衣咒", 323: "金刚咒", 328: "元灵归心术", 330: "风咒", 333: "风卷残云",
    334: "风雪冰天", 335: "鬼降", 346: "醉仙望月步", 348: "天罡战气", 349: "飞龙探云手",
    351: "梦蛇", 363: "万蚁噬象", 392: "酒神",
}


def u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def main():
    if len(sys.argv) < 2:
        sys.exit("用法: python verify_save.py <存档.rpg>")
    path = sys.argv[1]
    raw = open(path, "rb").read()
    print("文件: %s" % path)
    print("大小: %d 字节 (完整 SAVEDGAME_WIN = %d)" % (len(raw), WIN_SIZE))
    if len(raw) < WIN_SIZE:
        print("  ! 比完整结构短 %d 字节，尾部按引擎行为视为未初始化内存" % (WIN_SIZE - len(raw)))
    buf = raw + b"\x00" * max(0, WIN_SIZE - len(raw))

    print("\n-- 公共段 --")
    print("  存档次数 wSavedTimes = %d" % u16(buf, O_SAVED_TIMES))
    print("  场景 wNumScene       = %d" % u16(buf, O_NUM_SCENE))
    print("  视口 viewport        = (%d, %d)" % (u16(buf, O_VIEW_X), u16(buf, O_VIEW_Y)))
    print("  队伍最大索引         = %d (即队伍 %d 人)" % (u16(buf, O_PARTY_MEMBER), u16(buf, O_PARTY_MEMBER) + 1))
    print("  朝向/战斗速度/追击   = %d / %d / %d" % (u16(buf, O_PARTY_DIR), u16(buf, O_BATTLE_SPEED), u16(buf, O_CHASE_RANGE)))
    print("  金钱 dwCash          = %d" % struct.unpack_from("<I", buf, O_CASH)[0])

    print("\n-- 队伍表 rgParty --")
    party = []
    for i in range(MAX_PLAYABLE):
        role, x, y = u16(buf, O_PARTY + i * 10), u16(buf, O_PARTY + i * 10 + 2), u16(buf, O_PARTY + i * 10 + 4)
        tx, ty = u16(buf, O_TRAIL + i * 6), u16(buf, O_TRAIL + i * 6 + 2)
        flag = "" if i <= u16(buf, O_PARTY_MEMBER) else "  (超出队伍长度,不参战)"
        print("  [%d] role=%d %-6s 坐标(%d,%d) 跟随点(%d,%d)%s"
              % (i, role, ROLE_NAMES.get(role, "?"), x, y, tx, ty, flag))
        party.append(role)

    print("\n-- 角色表 PLAYERROLES --")
    bad = []
    for role in range(MAX_PLAYER_ROLES):
        lv = u16(buf, O_ROLES + R_LEVEL + role * 2)
        stats = {n: u16(buf, O_ROLES + off + role * 2) for n, off in
                 (("MaxHP", R_MAXHP), ("HP", R_HP), ("MaxMP", R_MAXMP), ("MP", R_MP),
                  ("攻", R_ATTACK), ("灵", R_MAGIC_POWER), ("防", R_DEFENSE),
                  ("身", R_DEXTERITY), ("逃", R_FLEE))}
        magics = [u16(buf, O_ROLES + R_MAGIC + (s * MAX_PLAYER_ROLES + role) * 2) for s in range(MAX_MAGICS)]
        magics = [m for m in magics if m]
        print("  role %d %-6s Lv%-3d MaxHP=%-4d HP=%-4d MaxMP=%-4d MP=%-4d 攻%-4d 灵%-4d 防%-4d 身%-4d 逃%-4d 仙术%d个"
              % (role, ROLE_NAMES.get(role, "?"), lv, stats["MaxHP"], stats["HP"], stats["MaxMP"], stats["MP"],
                 stats["攻"], stats["灵"], stats["防"], stats["身"], stats["逃"], len(magics)))
        if magics:
            print("        仙术: " + ", ".join("%d(%s)" % (m, MAGIC_KNOWN.get(m, "?")) for m in magics))
        if stats["HP"] > stats["MaxHP"] or stats["MP"] > stats["MaxMP"]:
            bad.append("role %d 当前 HP/MP 超过上限" % role)

    print("\n-- 经验表 ALLEXPERIENCE（每条只看等级）--")
    for role in range(MAX_PLAYER_ROLES):
        lvs = [u16(buf, O_EXP + k * MAX_PLAYER_ROLES * 8 + role * 8 + 4) for k in range(len(EXP_FIELDS))]
        if any(lvs):
            print("  role %d %-6s 八项等级 = %s" % (role, ROLE_NAMES.get(role, "?"), "/".join(str(x) for x in lvs)))

    def nonzero(off, size, stride):
        cnt = 0
        for i in range(size // stride):
            if any(buf[off + i * stride:off + (i + 1) * stride]):
                cnt += 1
        return cnt

    print("\n-- 脚本/场景/对象表 --")
    print("  场景表 SCENE[300]      非空 %d 条" % nonzero(O_SCENE, MAX_SCENES * 8, 8))
    print("  对象表 OBJECT[600]     非空 %d 条" % nonzero(O_OBJECTS, MAX_OBJECTS * OBJECT_SIZE, OBJECT_SIZE))
    print("  事件对象 EVENT[5500]   非空 %d 条" % nonzero(O_EVENTS, MAX_EVENT_OBJECTS * EVENT_SIZE, EVENT_SIZE))

    print("\n-- 判定 --")
    ok = True
    if u16(buf, O_NUM_SCENE) < 1 or u16(buf, O_NUM_SCENE) > MAX_SCENES:
        bad.append("wNumScene=%d 越界(1..300)" % u16(buf, O_NUM_SCENE))
    if party[0] != 0:
        bad.append("队伍 0 号位不是李逍遥(role 0)")
    for r in (0, 1):
        if u16(buf, O_ROLES + R_LEVEL + r * 2) != 99:
            bad.append("role %d 不是 99 级" % r)
    if u16(buf, O_PARTY_MEMBER) < 1 or party[1] != 1:
        bad.append("赵灵儿未在队伍 1 号位（读档后可能被开场脚本改动）")
    if nonzero(O_EVENTS, MAX_EVENT_OBJECTS * EVENT_SIZE, EVENT_SIZE) < 1000:
        bad.append("事件对象表几乎为空，场景脚本会缺失")
    if bad:
        ok = False
        print("  [问题]")
        for b in bad:
            print("   - " + b)
    else:
        print("  通过：结构可读，场景/队伍/角色/仙术/脚本表齐备")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
