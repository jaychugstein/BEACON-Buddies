#!/usr/bin/env python3
# Adds BEACON BUDDIES to the POOM's menu (under THE GAMER). Safe to run more than once, and works
# whether or not other apps (like PolterPoom) were added before it.
import re
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "applications/poom_menu/src/poom_menu.c"
src = open(path, encoding="utf-8").read()
if "menu_sigmon_show" in src:
    # already added: just make sure it carries the game's current name
    # (it was called SIGNAL BEASTS, then RADIO RASCALS)
    new_src = re.sub(r'\{"[^"]*", action_sigmon_\}', '{"BEACON BUDDIES", action_sigmon_}', src)
    if new_src != src:
        open(path, "w", encoding="utf-8").write(new_src)
        print("the game's menu name is now BEACON BUDDIES")
    else:
        print("BEACON BUDDIES is already in the menu")
    sys.exit(0)

def insert_after(text, anchor, add):
    i = text.find(anchor)
    if i < 0:
        sys.exit("could not find: " + anchor.strip())
    i += len(anchor)
    return text[:i] + add + text[i:]

def insert_before(text, anchor, add):
    i = text.find(anchor)
    if i < 0:
        sys.exit("could not find: " + anchor.strip())
    return text[:i] + add + text[i:]

src = insert_after(src, '#include "menu_imu_monitor.h"\n', '#include "menu_sigmon.h"\n')
src = insert_before(src, "static const poom_menu_item_t s_apps_beast[] = {",
    "/**\n"
    " * @brief Internal helper for `action_sigmon`.\n"
    " *\n"
    " * @return void\n"
    " */\n"
    "static void action_sigmon_(void)\n"
    "{\n"
    "    detach_menu_();\n"
    "    vTaskDelay(pdMS_TO_TICKS(180U));\n"
    "    menu_sigmon_show();\n"
    "}\n\n")
src = insert_after(src, "static const poom_menu_item_t s_apps_gamer[] = {\n",
    '    {"BEACON BUDDIES", action_sigmon_},\n')
open(path, "w", encoding="utf-8").write(src)
print("BEACON BUDDIES added to the menu (THE GAMER)")
