# gunvent: a gun vents when its button is pressed (Quest)

A gun's script does not vent at the press. It tells everyone (`nevt_to_all_vent_pressed`) and vents when its own copy of that event comes back
(`CR15NetGame::ComponentEventCB`, libr15 0x12635cc). That function finds the gun by its network id (`CR15NetIdCS::Actor`). On PC it found
nothing (seen on 2026-12-26 with PULSAR): the event named no actor, the script left it out, and only the server cooled the gun.

Here the event is given this player's gun when it is our own copy and names none. All others are left alone. The rule is
`runtime/src/combat/gun_event.h`, shared with PC, and covers `nevt_to_all_overheated` too, which is sent the same way.

Which gun is this player's: the game's one call to `CR15NetPlayerEquipmentCS::SetWeaponActor` (0x217d0b4), taken in its import table, says which
equipment has a gun; the record itself (+0x10 this machine's player, +0x38 and +0x40 the gun) is read, guarded, when such an event comes.
It runs when a gun changes and when a gun vents, not every frame.

Always on. Log: `gunvent: vent named no gun: ours put in (...)`, the first 200.

Tests: `tests/test_gunvent.cpp`, on a stand-in. On a headset: open.
