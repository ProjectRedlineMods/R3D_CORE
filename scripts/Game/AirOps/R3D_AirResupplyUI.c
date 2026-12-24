//! "Use the resupply radio" on the station: opens R3D_AirResupplyDialog for the player who uses it (local only)
class R3D_AirResupplyOpenAction : ScriptedUserAction
{
	protected R3D_AirResupplyStationComponent m_Station;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Station = R3D_AirResupplyStationComponent.Cast(pOwnerEntity.FindComponent(R3D_AirResupplyStationComponent));
	}

	override bool CanBeShownScript(IEntity user)
	{
		return m_Station && m_Station.IsBuilt();
	}

	override bool CanBePerformedScript(IEntity user)
	{
		if (!m_Station)
			return false;
		// players of another faction cannot use it
		Faction own = SCR_FactionManager.SGetLocalPlayerFaction();
		FactionAffiliationComponent fac = FactionAffiliationComponent.Cast(GetOwner().FindComponent(FactionAffiliationComponent));
		if (own && fac && fac.GetAffiliatedFaction() && fac.GetAffiliatedFaction() != own)
		{
			SetCannotPerformReason("#R3D-UI_EnemyRadio");
			return false;
		}
		return true;
	}

	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}

	override bool CanBroadcastScript()
	{
		return false;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!m_Station || pUserEntity != SCR_PlayerController.GetLocalControlledEntity())
			return;
		new R3D_AirResupplyDialog(m_Station);
	}

	override bool GetActionNameScript(out string outName)
	{
		outName = "#R3D-UI_AirResupplyRadio";
		return true;
	}
}

//! The resupply radio's menu: what a flight would bring, the time until the next one can be called in, the flight
//! under way, and "Request supply delivery" once ready
class R3D_AirResupplyDialog : SCR_ConfigurableDialogUi
{
	static const ResourceName PRESETS = "{9170785BF6C563AD}Configs/R3D/AirResupply/R3D_AirResupplyDialogs.conf";

	protected R3D_AirResupplyStationComponent m_Station;
	protected float m_fSinceUpdate = 1;
	protected bool m_bSent;

	void R3D_AirResupplyDialog(R3D_AirResupplyStationComponent station)
	{
		m_Station = station;
		SCR_ConfigurableDialogUi.CreateFromPreset(PRESETS, "R3D_AirResupply", this);
	}

	override void OnMenuOpen(SCR_ConfigurableDialogUiPreset preset)
	{
		super.OnMenuOpen(preset);
		Refresh();
	}

	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);
		m_fSinceUpdate += tDelta;
		if (m_fSinceUpdate < 0.5)
			return;
		m_fSinceUpdate = 0;
		if (!m_Station)
		{
			Close();
			return;
		}
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (!me || vector.Distance(me.GetOrigin(), m_Station.GetOwner().GetOrigin()) > 15)
		{
			Close();
			return;
		}
		Refresh();
	}

	protected void Refresh()
	{
		if (!m_Station)
			return;
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		string why = m_Station.WhyNot(me);
		string text;
		string aircraft = m_Station.GetAircraftName();
		if (aircraft.IsEmpty())
			aircraft = "Supply aircraft";
		if (!m_Station.GetAirfieldName().IsEmpty())
			text += string.Format("Airfield: %1\n", m_Station.GetAirfieldName());
		if (m_Station.GetSupplies() > 0)
			text += string.Format("%1 can bring %2 supplies to this base (the most it can land with here, within the base's free storage)\n", aircraft, m_Station.GetSupplies());
		float left = m_Station.GetCooldownLeft();
		if (left > 0)
			text += "\nNext supply flight available in " + R3D_AirResupplySystem.FormatTime(left) + "\n";
		else
			text += "\nA supply flight can be called in now\n";
		string flight = m_Station.GetFlightStatus();
		if (!flight.IsEmpty())
			text += "\nUnder way: " + flight + "\n";
		if (!why.IsEmpty() && left <= 0)
			text += "\n" + why;
		else if (!why.IsEmpty() && why.IndexOf("Next supply flight") != 0)
			text += "\n" + why;
		if (m_bSent)
			text += "\n\nRequest sent";
		SetMessage(text);
		SCR_InputButtonComponent button = FindButton("confirm");
		if (button)
			button.SetEnabled(why.IsEmpty() && !m_bSent);
	}

	override void OnConfirm()
	{
		// stays open: the answer comes back as a message and the state refreshes
		if (!m_Station || m_bSent)
			return;
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (!m_Station.WhyNot(me).IsEmpty())
			return;
		SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (!pc)
			return;
		pc.R3D_RequestAirResupply(m_Station);
		m_bSent = true;
		Refresh();
	}
}

//! Client -> server: the order, from the player's own controller (the server knows who asks); server -> client: the
//! answer and the flight's messages
modded class SCR_PlayerController
{
	void R3D_RequestAirResupply(R3D_AirResupplyStationComponent station)
	{
		if (!station)
			return;
		RplId id = Replication.FindItemId(station);
		if (Replication.IsServer())
			R3D_RpcAsk_AirResupply(id);
		else
			Rpc(R3D_RpcAsk_AirResupply, id);
	}

	protected ref R3D_CallLimit m_R3DResupplyLimit;	// server

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void R3D_RpcAsk_AirResupply(RplId stationId)
	{
		if (!m_R3DResupplyLimit)
			m_R3DResupplyLimit = new R3D_CallLimit(1, 5);
		if (!m_R3DResupplyLimit.TakeNow())
			return;
		R3D_AirResupplyStationComponent station = R3D_AirResupplyStationComponent.Cast(Replication.FindItem(stationId));
		R3D_AirResupplySystem sys = R3D_AirResupplySystem.Get();
		string why = "#R3D-UI_NotAvailable";
		if (station && sys)
			why = sys.RequestFlight(GetPlayerId(), station);
		if (why.IsEmpty())
			R3D_ShowAirResupplyMessage("Supply flight ordered");
		else
			R3D_ShowAirResupplyMessage("Supply flight not ordered: " + why);
	}

	//! Text keys inside a message ("#AR-Campaign_..." base names) in this player's language
	static string R3D_TranslateKeys(string text)
	{
		string result;
		int i = 0;
		int n = text.Length();
		while (i < n)
		{
			string ch = text.Get(i);
			if (ch != "#")
			{
				result += ch;
				i++;
				continue;
			}
			int j = i + 1;
			while (j < n)
			{
				string c = text.Get(j);
				int a = c.ToAscii();
				bool word = (a >= 48 && a <= 57) || (a >= 65 && a <= 90) || (a >= 97 && a <= 122) || c == "_" || c == "-";
				if (!word)
					break;
				j++;
			}
			string key = text.Substring(i, j - i);
			if (key.Length() > 1)
				result += WidgetManager.Translate(key);
			else
				result += key;
			i = j;
		}
		return result;
	}

	//! Server: show a message to this controller's player
	void R3D_ShowAirResupplyMessage(string text)
	{
		if (GetPlayerId() == SCR_PlayerController.GetLocalPlayerId())
			R3D_RpcDo_AirResupplyMessage(text);
		else
			Rpc(R3D_RpcDo_AirResupplyMessage, text);
	}

	//! Server: move this controller's player's character to a world position on the machine that owns its movement.
	//! A server-side teleport alone is undone by the owner's next movement update in multiplayer.
	//! Only that character, and only while it is not in another vehicle than `aircraft`: by the time the call arrives, or
	//! is tried again, the player may control someone else or have left on their own.
	void R3D_MoveOwnCharacter(notnull IEntity character, IEntity aircraft, vector pos)
	{
		RplId who = R3D_ItemId(character);
		RplId from = R3D_ItemId(aircraft);
		if (GetPlayerId() == SCR_PlayerController.GetLocalPlayerId())
			R3D_RpcDo_MoveOwnCharacter(who, from, pos, R3D_MOVE_TRIES);
		else
			Rpc(R3D_RpcDo_MoveOwnCharacter, who, from, pos, R3D_MOVE_TRIES);
	}

	protected static const int R3D_MOVE_TRIES = 8;	// getting out takes a moment: looked at again this many times, 0.6 s apart

	protected static RplId R3D_ItemId(IEntity e)
	{
		if (!e)
			return RplId.Invalid();
		RplComponent rpl = RplComponent.Cast(e.FindComponent(RplComponent));
		if (!rpl)
			return RplId.Invalid();
		return rpl.Id();
	}

	protected static IEntity R3D_ItemEntity(RplId id)
	{
		RplComponent rpl = RplComponent.Cast(Replication.FindItem(id));
		if (!rpl)
			return null;
		return rpl.GetEntity();
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void R3D_RpcDo_MoveOwnCharacter(RplId character, RplId aircraft, vector pos, int tries)
	{
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		BaseGameEntity ent = BaseGameEntity.Cast(me);
		if (!ent || me != R3D_ItemEntity(character))
			return;
		SCR_CompartmentAccessComponent acc = SCR_CompartmentAccessComponent.Cast(me.FindComponent(SCR_CompartmentAccessComponent));
		if (acc && acc.GetVehicle())
		{
			IEntity from = R3D_ItemEntity(aircraft);
			if (tries <= 0 || !from || acc.GetVehicle().GetRootParent() != from)
				return;
			// seated: get out here (this machine owns the character), then move once out
			acc.GetOutVehicle(EGetOutType.TELEPORT, -1, ECloseDoorAfterActions.INVALID, false);
			GetGame().GetCallqueue().CallLater(R3D_RpcDo_MoveOwnCharacter, 600, false, character, aircraft, pos, tries - 1);
			return;
		}
		vector mat[4];
		me.GetWorldTransform(mat);
		mat[3] = pos;
		ent.Teleport(mat);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void R3D_RpcDo_AirResupplyMessage(string text)
	{
		text = R3D_TranslateKeys(text);
		Print("R3D_AirResupply message: " + text, LogLevel.NORMAL);
		SCR_PopUpNotification popup = SCR_PopUpNotification.GetInstance();
		if (popup)
			popup.PopupMsg(text, 6);
	}
}
