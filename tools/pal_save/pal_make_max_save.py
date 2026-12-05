#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
pal_make_max_save.py —— 为《仙剑奇侠传 98 柔情版》(SDLPAL / pal-go) 生成或修改满级存档

两种模式：
  1) 生成（从游戏数据里的“默认状态”造一个全新存档，不需要现成存档）
       python pal_make_max_save.py gen  --game "H:\\...\\Pal98" --out 1.rpg
  2) 修改（把你正在玩的存档里的角色拉到满级，场景/剧情/物品全部保持原样）
       python pal_make_max_save.py patch 1.rpg --game "H:\\...\\Pal98" --out 1_max.rpg

存档字段来源：sdlpal/global.c 的 SAVEDGAME_WIN / PAL_SaveGame_Common，
所有字段都是 16 位小端、结构体无填充，偏移见下方常量。
"""

import argparse
import os
import struct
import sys

# ---------------------------------------------------------------- 常量

MAX_PLAYER_ROLES = 6
MAX_PLAYABLE_PLAYER_ROLES = 5
MAX_INVENTORY = 256
MAX_SCENES = 300
MAX_OBJECTS = 600
MAX_EVENT_OBJECTS = 5500
MAX_POISONS = 16
MAX_PLAYER_MAGICS = 32
MAX_LEVELS = 99
STAT_CAP = 999

# SAVEDGAME_COMMON 内的偏移
O_SAVED_TIMES = 0
O_VIEW_X, O_VIEW_Y = 2, 4
O_PARTY_MEMBER = 6
O_NUM_SCENE = 8
O_PALETTE_OFFSET = 10
O_PARTY_DIR = 12
O_MUSIC, O_BATTLE_MUSIC, O_BATTLE_FIELD = 14, 16, 18
O_SCREEN_WAVE = 20
O_BATTLE_SPEED = 22
O_COLLECT, O_LAYER, O_CHASE_RANGE, O_CHASE_CYCLES, O_FOLLOWER = 24, 26, 28, 30, 32
O_CASH = 40
O_PARTY = 44          # PARTY[5]，每项 10 字节
O_TRAIL = 94          # TRAIL[5]，每项 6 字节
O_EXP = 124           # ALLEXPERIENCE，384 字节
O_ROLES = 508         # PLAYERROLES，900 字节
O_POISON = 1408       # [16][5] * 4
O_INVENTORY = 1728    # [256] * 6
O_SCENE = 3264        # SCENE[300] * 8
COMMON_SIZE = 5664
OBJECT_SIZE = 14
EVENT_SIZE = 32
O_OBJECTS = COMMON_SIZE
O_EVENTS = COMMON_SIZE + MAX_OBJECTS * OBJECT_SIZE
WIN_SIZE = O_EVENTS + MAX_EVENT_OBJECTS * EVENT_SIZE

# PLAYERROLES 内的偏移（字节）
R_AVATAR = 0
R_SPRITE_BATTLE = 12
R_SPRITE = 24
R_NAME = 36
R_ATTACK_ALL = 48
R_LEVEL = 72
R_MAXHP = 84
R_MAXMP = 96
R_HP = 108
R_MP = 120
R_EQUIP = 132
R_ATTACK = 204
R_MAGIC_POWER = 216
R_DEFENSE = 228
R_DEXTERITY = 240
R_FLEE = 252
R_POISON_RES = 264
R_ELEM_RES = 276
R_MAGIC = 384
R_DEATH_SOUND = 816

EXP_FIELDS = ["rgPrimaryExp", "rgHealthExp", "rgMagicExp", "rgAttackExp",
              "rgMagicPowerExp", "rgDefenseExp", "rgDexterityExp", "rgFleeExp"]
EXP_STRUCT_SIZE = 8   # wExp, wReserved, wLevel, wCount

# 角色编号（PAL 默认顺序）
ROLE_NAMES = {0: "李逍遥", 1: "赵灵儿", 2: "林月如", 3: "阿奴", 4: "巫后", 5: "？"}


# ---------------------------------------------------------------- MKF

def mkf_chunks(path):
    """返回 [(offset, length), ...]；MKF 头部是连续偏移表，各块首尾相接。"""
    data = open(path, "rb").read()
    first = struct.unpack_from("<I", data, 0)[0]
    # 头部长度 = 第一个块偏移；块数 = 头部长度/4 - 1
    n = first // 4 - 1
    offs = list(struct.unpack_from("<%dI" % (n + 1), data, 0))
    assert offs[0] == first
    chunks = []
    for i in range(n):
        chunks.append((offs[i], offs[i + 1] - offs[i]))
    return data, chunks


def chunk_bytes(path, index):
    data, chunks = mkf_chunks(path)
    off, length = chunks[index]
    return data[off:off + length]


# ---------------------------------------------------------------- 工具

def put16(buf, off, val):
    struct.pack_into("<H", buf, off, val & 0xFFFF)


def get16(buf, off):
    return struct.unpack_from("<H", buf, off)[0]


def pad(data, size):
    return data[:size] + b"\x00" * max(0, size - len(data))


def learn_magics(game_dir, role):
    """从 DATA.MKF#6 (LEVELUPMAGIC_ALL) 取出该角色到满级为止应该会的仙术。"""
    try:
        blob = chunk_bytes(os.path.join(game_dir, "Data.mkf"), 6)
    except Exception:
        return []
    entry = MAX_PLAYABLE_PLAYER_ROLES * 4  # 5 个角色 × (wLevel, wMagic)
    out = []
    for i in range(len(blob) // entry):
        w_level = get16(blob, i * entry + role * 4)
        w_magic = get16(blob, i * entry + role * 4 + 2)
        if 0 < w_level <= MAX_LEVELS and 0 < w_magic and w_magic not in out:
            out.append(w_magic)
    return out[:MAX_PLAYER_MAGICS]


# ---------------------------------------------------------------- 核心操作

def max_role(buf, role, magics):
    base = O_ROLES
    for fld in (R_LEVEL, R_MAXHP, R_MAXMP, R_HP, R_MP, R_ATTACK,
                R_MAGIC_POWER, R_DEFENSE, R_DEXTERITY, R_FLEE):
        put16(buf, base + fld + role * 2, STAT_CAP if fld != R_LEVEL else MAX_LEVELS)
    put16(buf, base + R_POISON_RES + role * 2, STAT_CAP)
    for i in range(5):
        put16(buf, base + R_ELEM_RES + (i * MAX_PLAYER_ROLES + role) * 2, STAT_CAP)
    # 仙术表清空后按等级表重填
    for slot in range(MAX_PLAYER_MAGICS):
        put16(buf, base + R_MAGIC + (slot * MAX_PLAYER_ROLES + role) * 2, 0)
    for slot, m in enumerate(magics):
        put16(buf, base + R_MAGIC + (slot * MAX_PLAYER_ROLES + role) * 2, m)
    # 八类经验全部置为满级、经验值 0
    for k in range(len(EXP_FIELDS)):
        e = O_EXP + k * MAX_PLAYER_ROLES * EXP_STRUCT_SIZE + role * EXP_STRUCT_SIZE
        put16(buf, e + 0, 0)              # wExp
        put16(buf, e + 2, 0)              # wReserved
        put16(buf, e + 4, MAX_LEVELS)     # wLevel
        put16(buf, e + 6, 0)              # wCount


def ensure_party(buf, roles):
    """把指定角色放进队伍；已在队里就保持原位，不改变场景坐标。"""
    cur = get16(buf, O_PARTY_MEMBER)
    members = [get16(buf, O_PARTY + i * 10) for i in range(MAX_PLAYABLE_PLAYER_ROLES)]
    leader_x = get16(buf, O_PARTY + 2)
    leader_y = get16(buf, O_PARTY + 4)

    for role in roles:
        if role in members[:cur + 1]:
            continue
        # 找一个空槽
        for i in range(MAX_PLAYABLE_PLAYER_ROLES):
            if members[i] == 0 and i != 0:
                put16(buf, O_PARTY + i * 10 + 0, role)
                put16(buf, O_PARTY + i * 10 + 2, leader_x)
                put16(buf, O_PARTY + i * 10 + 4, leader_y)
                put16(buf, O_TRAIL + i * 6 + 0, leader_x)
                put16(buf, O_TRAIL + i * 6 + 2, leader_y)
                members[i] = role
                cur = max(cur, i)
                break
    put16(buf, O_PARTY_MEMBER, min(cur, MAX_PLAYABLE_PLAYER_ROLES - 1))


def max_save(buf, roles, game_dir, cash=None, verbose=True):
    for role in roles:
        magics = learn_magics(game_dir, role) if game_dir else []
        max_role(buf, role, magics)
        if verbose:
            print("  %s(role %d) -> Lv%d, HP/MP/攻/防/灵/身 %d, 仙术 %d 个 %s"
                  % (ROLE_NAMES.get(role, "?"), role, MAX_LEVELS, STAT_CAP,
                     len(magics), magics if magics else ""))
    ensure_party(buf, roles)
    if cash is not None:
        struct.pack_into("<I", buf, O_CASH, cash)


# ---------------------------------------------------------------- 两种模式

def do_gen(args):
    sss = os.path.join(args.game, "Sss.mkf")
    data = os.path.join(args.game, "Data.mkf")
    for p in (sss, data):
        if not os.path.exists(p):
            sys.exit("找不到 %s，请用 --game 指向仙剑 98 的安装目录" % p)

    events = pad(chunk_bytes(sss, 0), MAX_EVENT_OBJECTS * EVENT_SIZE)
    scenes = pad(chunk_bytes(sss, 1), MAX_SCENES * 8)
    objects = pad(chunk_bytes(sss, 2), MAX_OBJECTS * OBJECT_SIZE)
    roles_blob = pad(chunk_bytes(data, 3), 900)

    buf = bytearray(WIN_SIZE)
    # 与 PAL_LoadDefaultGame() 完全一致的初始状态
    put16(buf, O_SAVED_TIMES, 1)
    put16(buf, O_VIEW_X, 0)
    put16(buf, O_VIEW_Y, 0)
    put16(buf, O_PARTY_MEMBER, 0)
    put16(buf, O_NUM_SCENE, 1)
    put16(buf, O_PALETTE_OFFSET, 0)
    put16(buf, O_PARTY_DIR, 0)
    put16(buf, O_MUSIC, 0)
    put16(buf, O_BATTLE_MUSIC, 0)
    put16(buf, O_BATTLE_FIELD, 0)
    put16(buf, O_SCREEN_WAVE, 0)
    put16(buf, O_BATTLE_SPEED, 2)
    put16(buf, O_COLLECT, 0)
    put16(buf, O_LAYER, 0)
    put16(buf, O_CHASE_RANGE, 1)
    put16(buf, O_CHASE_CYCLES, 0)
    put16(buf, O_FOLLOWER, 0)
    struct.pack_into("<I", buf, O_CASH, args.cash)

    # 主角默认是 0 号角色，写进 rgParty[0]
    put16(buf, O_PARTY, 0)
    put16(buf, O_PARTY + 2, 0)
    put16(buf, O_PARTY + 4, 0)

    buf[O_ROLES:O_ROLES + 900] = roles_blob
    buf[O_SCENE:O_SCENE + MAX_SCENES * 8] = scenes
    buf[O_OBJECTS:O_OBJECTS + MAX_OBJECTS * OBJECT_SIZE] = objects
    buf[O_EVENTS:O_EVENTS + MAX_EVENT_OBJECTS * EVENT_SIZE] = events

    # 只把 0/1 号角色（李逍遥、赵灵儿）拉满，其余保持默认
    max_save(buf, args.roles, args.game, cash=None)
    # 其余角色的经验等级跟着角色表走
    for role in range(MAX_PLAYER_ROLES):
        lv = get16(buf, O_ROLES + R_LEVEL + role * 2)
        for k in range(len(EXP_FIELDS)):
            e = O_EXP + k * MAX_PLAYER_ROLES * EXP_STRUCT_SIZE + role * EXP_STRUCT_SIZE
            put16(buf, e + 4, lv)

    open(args.out, "wb").write(buf)
    print("已生成 %s (%d 字节)：场景 1，队伍 %s"
          % (args.out, len(buf), "+".join(ROLE_NAMES[r] for r in args.roles)))


def do_patch(args):
    src = args.base
    raw = bytearray(open(src, "rb").read())
    if len(raw) < O_ROLES + 900:
        sys.exit("这个文件太小（%d 字节），不像仙剑存档" % len(raw))
    # 允许比完整结构短（引擎自己写出来的就是 sss0+14064），补零以便就地改字段
    if len(raw) < WIN_SIZE:
        raw.extend(b"\x00" * (WIN_SIZE - len(raw)))
    max_save(raw, args.roles, args.game, cash=args.cash)
    scene = get16(raw, O_NUM_SCENE)
    open(args.out, "wb").write(raw)
    print("已写出 %s：场景 %d，队伍 %d 人，角色 %s 已满级"
          % (args.out, scene, get16(raw, O_PARTY_MEMBER) + 1,
             "、".join(ROLE_NAMES[r] for r in args.roles)))


def main():
    ap = argparse.ArgumentParser(description="仙剑98 满级存档生成/修改")
    ap.add_argument("mode", choices=["gen", "patch"])
    ap.add_argument("base", nargs="?", help="patch 模式的输入存档")
    ap.add_argument("--game", default=None, help="仙剑98 安装目录（要读 Data.mkf / Sss.mkf）")
    ap.add_argument("--out", default="1.rpg")
    ap.add_argument("--roles", default="0,1", help="要拉满的角色编号，默认 0,1（李逍遥、赵灵儿）")
    ap.add_argument("--cash", type=int, default=999999)
    ap.add_argument("--all-roles", action="store_true", help="六名角色全部拉满")
    args = ap.parse_args()

    args.roles = [int(x) for x in args.roles.split(",")] if not args.all_roles else list(range(MAX_PLAYER_ROLES))
    for r in args.roles:
        if not 0 <= r < MAX_PLAYER_ROLES:
            sys.exit("角色编号超出范围: %d" % r)

    if args.mode == "gen" and not args.game:
        sys.exit("gen 模式需要 --game <仙剑98安装目录>")
    if args.mode == "patch":
        if not args.base:
            sys.exit("用法: python pal_make_max_save.py patch 1.rpg --out 1_max.rpg")
        do_patch(args)
    else:
        do_gen(args)


if __name__ == "__main__":
    main()
