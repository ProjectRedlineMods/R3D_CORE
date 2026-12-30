//! One binding of a row: an input action and, when the action has several directions, the binding's preset name as in
//! Configs/System/keyBindingMenu.conf ("flapsUp"). An empty preset takes whatever the action is bound to.
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sAction")]
class R3D_ControlsHintKey
{
	[Attribute("", desc: "Input action, e.g. R3D_AirplaneFlaps")]
	string m_sAction;

	[Attribute("", desc: "Preset of the binding (m_sPreset in keyBindingMenu.conf), empty for any")]
	string m_sPreset;

	static R3D_ControlsHintKey Create(string action, string preset)
	{
		R3D_ControlsHintKey key = new R3D_ControlsHintKey();
		key.m_sAction = action;
		key.m_sPreset = preset;
		return key;
	}
}

//! One line of the popup: a name on the left and its keys on the right
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sLabel")]
class R3D_ControlsHintRow
{
	[Attribute("", desc: "Name shown on the left")]
	string m_sLabel;

	[Attribute("", desc: "Bindings shown on the right, usually one, or two for opposite directions")]
	ref array<ref R3D_ControlsHintKey> m_aKeys;

	[Attribute("", desc: "Keyboard and mouse only: a mouse movement that does the same, e.g. mouse:x_rel. Shown when the action is bound to it")]
	string m_sMouseAxis;

	//! Joystick only: one binding that stands for the whole row when the player has set it (a throttle lever)
	ref R3D_ControlsHintKey m_Lever;

	//! Held together with the keys of the row
	ref R3D_ControlsHintKey m_Modifier;

	//! Bindings shown instead of the row's own when the player has set all of them (trim switches)
	ref array<ref R3D_ControlsHintKey> m_aDirectKeys;
	ref array<ref R3D_ControlsHintKey> m_aWheelKeys;	// steps on the mouse wheel, shown if there are no keys of their own

	static R3D_ControlsHintRow Create(string label, string action, string preset, string oppositePreset = "", string mouseAxis = "")
	{
		R3D_ControlsHintRow row = new R3D_ControlsHintRow();
		row.m_sLabel = label;
		row.m_sMouseAxis = mouseAxis;
		row.m_aKeys = {};
		row.m_aKeys.Insert(R3D_ControlsHintKey.Create(action, preset));
		if (!oppositePreset.IsEmpty())
			row.m_aKeys.Insert(R3D_ControlsHintKey.Create(action, oppositePreset));
		return row;
	}
}

[EntityEditorProps(category: "GameScripted/Vehicle", description: "Popup with the basic flight controls, shown to a pilot the first time")]
class R3D_ControlsHintComponentClass : ScriptComponentClass
{
}

//! A short popup with the basic controls, for the player at the controls of an aircraft for the first time since the
//! server started (Arma Reforger). It shows the player's own bindings, takes no input and fades out by itself.
//! The server remembers who has seen it (R3D_ControlsHintMemory). See docs/CONTROLS_POPUP.md.
class R3D_ControlsHintComponent : ScriptComponent
{
	[Attribute("", desc: "Name of the aircraft, the popup's heading. Aircraft with the same name count as one: a player sees the popup once for all of them")]
	protected string m_sTitle;

	[Attribute("1", desc: "List the flaps")]
	protected bool m_bFlaps;

	[Attribute("1", desc: "List the landing gear")]
	protected bool m_bGear;

	[Attribute("1", desc: "List the trim")]
	protected bool m_bTrim;

	[Attribute("0", desc: "List the air brake")]
	protected bool m_bAirBrake;

	[Attribute("1", desc: "List the wheel brakes")]
	protected bool m_bWheelBrakes;

	[Attribute("0", desc: "List the fire button")]
	protected bool m_bWeapons;

	[Attribute("0", desc: "List the eject key")]
	protected bool m_bEject;

	[Attribute("", desc: "More rows, below the others")]
	protected ref array<ref R3D_ControlsHintRow> m_aExtraRows;

	static const int ASK_DELAY = 1000;	// ms at the controls before the popup may come

	//------------------------------------------------------------------------------------------------
	string GetTitle()
	{
		return m_sTitle;
	}

	//------------------------------------------------------------------------------------------------
	//! The rows of this aircraft, from top to bottom
	void GetRows(notnull array<ref R3D_ControlsHintRow> rows)
	{
		R3D_ControlsHintRow throttle = R3D_ControlsHintRow.Create("Throttle up / down", "R3D_AirplaneThrust", "thrustIncrease", "thrustDecrease");
		throttle.m_Lever = R3D_ControlsHintKey.Create("R3D_AirplaneThrottleLever", "throttleLever");
		rows.Insert(throttle);
		rows.Insert(R3D_ControlsHintRow.Create("Nose up / down", "R3D_AirplaneElevators", "back", "forward", "mouse:y_rel"));
		rows.Insert(R3D_ControlsHintRow.Create("Roll left / right", "R3D_AirplaneAilerons", "left", "right", "mouse:x_rel"));
		rows.Insert(R3D_ControlsHintRow.Create("Rudder left / right", "R3D_AirplaneRudder", "rudderLeft", "rudderRight"));
		if (m_bTrim)
			AddTrimRows(rows);
		if (m_bFlaps)
			rows.Insert(R3D_ControlsHintRow.Create("Flaps up / down", "R3D_AirplaneFlaps", "flapsUp", "flapsDown"));
		if (m_bGear)
			rows.Insert(R3D_ControlsHintRow.Create("Landing gear", "R3D_AirplaneToggleGear", "toggleGear"));
		if (m_bAirBrake)
			rows.Insert(R3D_ControlsHintRow.Create("Air brake", "R3D_AirplaneSpeedBrake", "airBrake"));
		if (m_bWheelBrakes)
			rows.Insert(R3D_ControlsHintRow.Create("Wheel brakes", "R3D_AirplaneWheelBrake", "wheelBrake"));
		if (m_bWeapons)
			rows.Insert(R3D_ControlsHintRow.Create("Fire weapon", "R3D_VehicleFire", "fire"));
		R3D_DecoyFlareComponent decoys = R3D_DecoyFlareComponent.Cast(GetOwner().FindComponent(R3D_DecoyFlareComponent));
		if (decoys && decoys.HasLaunchers())
			rows.Insert(R3D_ControlsHintRow.Create("Flares (manual mode)", R3D_DecoyTrigger.ACTION, "releaseDecoys"));
		if (m_bEject)
			rows.Insert(R3D_ControlsHintRow.Create("Eject (hold)", "R3D_AirplaneEject", "eject"));
		if (!m_aExtraRows)
			return;
		foreach (R3D_ControlsHintRow row : m_aExtraRows)
		{
			if (row && row.m_aKeys)
				rows.Insert(row);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The nose is trimmed with left Alt and the mouse wheel. Without a wheel, and for the roll, trimming is the trim modifier
	//! held while moving the stick; keys of their own are not set until the player does. The rudder is trimmed the same way, which the popup leaves out to stay short.
	protected void AddTrimRows(notnull array<ref R3D_ControlsHintRow> rows)
	{
		R3D_ControlsHintKey modifier = R3D_ControlsHintKey.Create("R3D_AirplaneTrimModifierNew", "trimModifier");
		R3D_ControlsHintRow nose = R3D_ControlsHintRow.Create("Trim nose up / down", "R3D_AirplaneElevators", "back", "forward");
		nose.m_Modifier = modifier;
		nose.m_aDirectKeys = {};
		nose.m_aDirectKeys.Insert(R3D_ControlsHintKey.Create("R3D_AirplaneTrimPitch", "trimNoseUp"));
		nose.m_aDirectKeys.Insert(R3D_ControlsHintKey.Create("R3D_AirplaneTrimPitch", "trimNoseDown"));
		nose.m_aWheelKeys = {};
		nose.m_aWheelKeys.Insert(R3D_ControlsHintKey.Create("R3D_AirplaneTrimWheel", "trimWheelUp"));
		nose.m_aWheelKeys.Insert(R3D_ControlsHintKey.Create("R3D_AirplaneTrimWheel", "trimWheelDown"));
		rows.Insert(nose);
		R3D_ControlsHintRow roll = R3D_ControlsHintRow.Create("Trim roll left / right", "R3D_AirplaneAilerons", "left", "right");
		roll.m_Modifier = modifier;
		roll.m_aDirectKeys = {};
		roll.m_aDirectKeys.Insert(R3D_ControlsHintKey.Create("R3D_AirplaneTrimRoll", "trimRollLeft"));
		roll.m_aDirectKeys.Insert(R3D_ControlsHintKey.Create("R3D_AirplaneTrimRoll", "trimRollRight"));
		rows.Insert(roll);
		rows.Insert(R3D_ControlsHintRow.Create("Reset trim", "R3D_AirplaneTrimReset", "resetTrim"));
	}

	//------------------------------------------------------------------------------------------------
	//! This machine's player got the controls (ADM_AirplaneInput)
	void OnControlsTaken()
	{
		if (m_sTitle.IsEmpty())
			return;
		ScriptCallQueue queue = GetGame().GetCallqueue();
		queue.Remove(AskServer);
		queue.CallLater(AskServer, ASK_DELAY, false);
	}

	//------------------------------------------------------------------------------------------------
	bool IsLocalPlayerFlying()
	{
		ADM_AirplaneInput input = ADM_AirplaneInput.Cast(GetOwner().FindComponent(ADM_AirplaneInput));
		return input && input.IsControlActive();
	}

	//------------------------------------------------------------------------------------------------
	protected void AskServer()
	{
		SCR_PlayerController player = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (player && IsLocalPlayerFlying())
			player.R3D_AskControlsHint(this);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(AskServer);
		super.OnDelete(owner);
	}
}

//! Server: which players have had the popup for which aircraft. Kept in memory only, so a restarted server starts empty;
//! a player who leaves and comes back while the server runs is still known.
class R3D_ControlsHintMemory
{
	protected static ref set<string> s_Seen;
	protected static BaseWorld s_World;	// a new scenario on the same server process starts empty too

	//------------------------------------------------------------------------------------------------
	//! True the first time for this player and aircraft, and remembers it
	static bool TakeFirst(int playerId, string title)
	{
		if (playerId <= 0 || title.IsEmpty())
			return false;
		BaseWorld world = GetGame().GetWorld();
		if (!s_Seen || s_World != world)
		{
			s_Seen = new set<string>();
			s_World = world;
		}
		return s_Seen.Insert(GetPlayerKey(playerId) + "|" + title);
	}

	//------------------------------------------------------------------------------------------------
	//! Server, for mods that put a player into an aircraft they have been flying already (e.g. one that arrives from
	//! another server): no popup for it. Call it before or as soon as the player is in the seat.
	static void MarkSeen(int playerId, IEntity aircraft)
	{
		if (!aircraft)
			return;
		R3D_ControlsHintComponent hint = R3D_ControlsHintComponent.Cast(aircraft.FindComponent(R3D_ControlsHintComponent));
		if (hint)
			TakeFirst(playerId, hint.GetTitle());
	}

	//------------------------------------------------------------------------------------------------
	//! The player's identity stays the same after a reconnect, the player number does not
	protected static string GetPlayerKey(int playerId)
	{
		string identity;
		if (GetGame().GetPlayerManager().IsPlayerConnected(playerId))	// asking for anybody else is a script error
			identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		UUID none = UUID.NULL_UUID;
		string noIdentity = none;
		if (identity.IsEmpty() || identity == noIdentity)
			return "player " + playerId;
		return identity;
	}
}

modded class SCR_PlayerController
{
	protected ref R3D_CallLimit m_R3DControlsHintLimit;	// server

	//------------------------------------------------------------------------------------------------
	void R3D_AskControlsHint(notnull R3D_ControlsHintComponent hint)
	{
		if (Replication.IsServer())
		{
			if (R3D_ControlsHintMemory.TakeFirst(GetPlayerId(), hint.GetTitle()))
				R3D_ControlsHintDisplay.Show(hint);
			return;
		}
		// the hint component itself has nothing to replicate and so no id of its own: the aircraft's goes over
		RplComponent rpl = RplComponent.Cast(hint.GetOwner().FindComponent(RplComponent));
		if (rpl && rpl.Id().IsValid())
			Rpc(R3D_RpcAsk_ControlsHint, rpl.Id());
	}

	//------------------------------------------------------------------------------------------------
	protected R3D_ControlsHintComponent R3D_FindControlsHint(RplId aircraftId)
	{
		RplComponent rpl = RplComponent.Cast(Replication.FindItem(aircraftId));
		if (!rpl || !rpl.GetEntity())
			return null;
		return R3D_ControlsHintComponent.Cast(rpl.GetEntity().FindComponent(R3D_ControlsHintComponent));
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void R3D_RpcAsk_ControlsHint(RplId aircraftId)
	{
		if (!m_R3DControlsHintLimit)
			m_R3DControlsHintLimit = new R3D_CallLimit(1, 5);
		if (!m_R3DControlsHintLimit.TakeNow())
			return;
		R3D_ControlsHintComponent hint = R3D_FindControlsHint(aircraftId);
		if (hint && R3D_ControlsHintMemory.TakeFirst(GetPlayerId(), hint.GetTitle()))
			Rpc(R3D_RpcDo_ControlsHint, aircraftId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void R3D_RpcDo_ControlsHint(RplId aircraftId)
	{
		R3D_ControlsHintComponent hint = R3D_FindControlsHint(aircraftId);
		if (hint)
			R3D_ControlsHintDisplay.Show(hint);
	}
}
