Scriptname LeakyBarrelsTest Hidden
{Console harness for Leaky Barrels, exposed through ConsoleUtil Extended by
SKSE\CustomConsole\LeakyBarrels.yaml: "barrel place".
Returned strings print to the console; they must never contain a percent sign.}

; The z of the floor under a spot near the player, from LeakyBarrels.dll; z itself if there is none.
Float Function FloorUnder(Float x, Float y, Float z) global native

; Puts a mead barrel in front of the player, its tap towards them.
; Params in YAML order: distance, height, turn
String Function Place(Float distance, Float height, Float turn) global
	Return Put("mead", distance, height, turn)
EndFunction

; The same with any barrel that leaks. Where Dynamic Things Alternative has one of its own,
; that is the one: the game shows it too, and bottles are filled at it.
; Params in YAML order: kind, distance, height, turn
String Function Put(String kind, Float distance, Float height, Float turn) global
	Int id
	Int swapped = 0
	String plugin = "Skyrim.esm"
	If kind == "mead"
		id = 0x0001E3A3
		swapped = 0x0000082A
	ElseIf kind == "blood"
		id = 0x0000482D
		swapped = 0x00000895
		plugin = "Dawnguard.esm"
	ElseIf kind == "rain"
		id = 0x00092129
	ElseIf kind == "bloodrain"
		id = 0x000042BC
		plugin = "Dawnguard.esm"
	ElseIf kind == "vat"
		id = 0x0007D78C
		swapped = 0x00000838
	ElseIf kind == "sovngarde"
		id = 0x0006068F
		swapped = 0x0000085B
		height = height + 155.0 ; its origin is its middle
	ElseIf kind == "oil"
		id = 0x000EEE06
	ElseIf kind == "cask"
		id = 0x0007F871
		swapped = 0x00000827
		height = height + 26.0
	ElseIf kind == "named" ; an ordinary barrel, told by its name "Mead Barrel"
		id = 0x0008836B
	ElseIf kind == "plain"
		id = 0x0008771D
	ElseIf kind == "wine"
		id = 0x0018916C
		plugin = "BSHeartland.esm"
	ElseIf kind == "keg"
		id = 0x0010523F
		plugin = "BSHeartland.esm"
		height = height + 68.0
	Else
		Return "No such kind. Try mead, blood, rain, bloodrain, vat, sovngarde, oil, cask, named, plain, wine or keg."
	EndIf
	Form base
	If swapped && Game.IsPluginInstalled("Dynamic Things Alternative.esp")
		base = Game.GetFormFromFile(swapped, "Dynamic Things Alternative.esp")
	EndIf
	If !base
		base = Game.GetFormFromFile(id, plugin)
	EndIf
	ObjectReference player = Game.GetPlayer()
	If !base
		Return "That barrel is missing from " + plugin + "."
	EndIf
	; disabled until it stands in place: it is made inside the player, tilted as they look
	ObjectReference barrel = player.PlaceAtMe(base, 1, false, true)
	If !barrel
		Return "The game placed nothing."
	EndIf
	; on the floor there, which is not at the height of the player's feet on a slope
	Float facing = player.GetAngleZ()
	Float dx = distance * Math.Sin(facing)
	Float dy = distance * Math.Cos(facing)
	Float feet = player.GetPositionZ()
	Float ground = FloorUnder(player.GetPositionX() + dx, player.GetPositionY() + dy, feet)
	barrel.MoveTo(player, dx, dy, ground - feet + height, false)
	barrel.SetAngle(0.0, 0.0, facing + turn)
	barrel.Enable()
	Return "Barrel placed. Close the console and shoot it."
EndFunction

; Gives the player a hunting bow, if they have none, and iron arrows, and equips both.
; Params in YAML order: arrows
String Function Bow(Int arrows) global
	Actor player = Game.GetPlayer()
	Form huntingBow = Game.GetFormFromFile(0x00013985, "Skyrim.esm")
	Form ironArrow = Game.GetFormFromFile(0x0001397D, "Skyrim.esm")
	If !huntingBow || !ironArrow
		Return "The bow or the arrows are missing from Skyrim.esm."
	EndIf
	If player.GetItemCount(huntingBow) < 1
		player.AddItem(huntingBow, 1, true)
	EndIf
	If arrows > 0
		player.AddItem(ironArrow, arrows, true)
	EndIf
	player.EquipItem(huntingBow, false, true)
	player.EquipItem(ironArrow, false, true)
	Return "Hunting bow and " + arrows + " iron arrows given and equipped."
EndFunction
