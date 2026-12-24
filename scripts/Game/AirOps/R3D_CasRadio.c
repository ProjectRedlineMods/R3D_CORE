//! Six digits identify one 100 m square. Both the form and the map use its center.
class R3D_CasGrid
{
	static string Axis(float value)
	{
		int square = Math.Floor(value / 100);
		string s = square.ToString();
		while (s.Length() < 3)
			s = "0" + s;
		return s;
	}

	static string Label(vector p)
	{
		return Axis(p[0]) + " " + Axis(p[2]);
	}

	static bool Parse(string text, out vector pos)
	{
		text.TrimInPlace();
		int divider = text.IndexOf(" ");
		if (divider >= 0)
		{
			string north = text.Substring(divider, text.Length() - divider);
			north.TrimInPlace();
			if (north.Length() != divider)
				return false;
			text = text.Substring(0, divider) + north;
		}
		int n = text.Length();
		if (n != 6)
			return false;
		for (int i = 0; i < n; i++)
		{
			int digit = text.Get(i).ToAscii();
			if (digit < 48 || digit > 57)
				return false;
		}
		float x = text.Substring(0, 3).ToInt() * 100 + 50;
		float z = text.Substring(3, 3).ToInt() * 100 + 50;
		pos = Vector(x, 0, z);
		return true;
	}
}

modded class SCR_PlayerController
{
	protected ref R3D_CasOrder m_R3DCasPending;
	ref R3D_CasOrder m_R3DCasDraft; // Local, short-lived form state while the caller throws friendly smoke.
	protected ref SCR_MapMarkerBase m_R3DCasZone;
	protected vector m_vR3DCasZone;
	protected string m_sR3DCasZoneFaction;
	protected int m_iR3DCasZoneTries;
	// Server: requests this player may still send. The form sends one at a time, at most every few seconds.
	protected ref R3D_CallLimit m_R3DCasLimit;

	// Send the point only to friendly controllers. A local marker never enters the global marker list.
	void R3D_CasZone(bool show, string factionKey, vector point = vector.Zero)
	{
		if (GetPlayerId() == SCR_PlayerController.GetLocalPlayerId())
			RpcDo_R3DCasZone(show, factionKey, point);
		else
			Rpc(RpcDo_R3DCasZone, show, factionKey, point);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_R3DCasZone(bool show, string factionKey, vector point)
	{
		// On a faction switch the new marker may arrive before the old flight clears its marker.
		if (!show && factionKey != m_sR3DCasZoneFaction)
			return;
		GetGame().GetCallqueue().Remove(R3D_ShowCasZone);
		SCR_MapMarkerManagerComponent mgr = SCR_MapMarkerManagerComponent.GetInstance();
		if (m_R3DCasZone && mgr)
		{
			// Off the visible part of the map it sits in another list, which RemoveStaticMarker does not look at.
			m_R3DCasZone.SetBlocked(false);
			mgr.SetStaticMarkerDisabled(m_R3DCasZone, false);
			mgr.RemoveStaticMarker(m_R3DCasZone);
		}
		m_R3DCasZone = null;
		m_sR3DCasZoneFaction = "";
		if (!show)
			return;
		m_sR3DCasZoneFaction = factionKey;
		m_vR3DCasZone = point;
		m_iR3DCasZoneTries = 30;
		R3D_ShowCasZone();
	}

	//! The server sends the point once. A player who just joined or changed sides may not have
	//! the map or their new faction yet: try again.
	protected void R3D_ShowCasZone()
	{
		SCR_MapMarkerManagerComponent mgr = SCR_MapMarkerManagerComponent.GetInstance();
		Faction faction = R3D_CasAccess.PlayerFaction(GetPlayerId());
		if (!faction || faction.GetFactionKey() != m_sR3DCasZoneFaction || !mgr || !mgr.GetMarkerConfig())
		{
			m_iR3DCasZoneTries--;
			if (m_iR3DCasZoneTries > 0)
				GetGame().GetCallqueue().CallLater(R3D_ShowCasZone, 2000);
			return;
		}
		if (!mgr.GetMarkerConfig().GetMarkerEntryConfigByType(SCR_EMapMarkerType.PLACED_CUSTOM))
			return;
		int index = GetGame().GetFactionManager().GetFactionIndex(faction);
		if (index < 0 || index > 30)
			return;
		m_R3DCasZone = new SCR_MapMarkerBase();
		m_R3DCasZone.SetType(SCR_EMapMarkerType.PLACED_CUSTOM);
		m_R3DCasZone.SetIconEntry(SCR_EScenarioFrameworkMarkerCustom.CIRCLE);
		m_R3DCasZone.SetColorEntry(SCR_EScenarioFrameworkMarkerCustomColor.REFORGER_ORANGE);
		m_R3DCasZone.SetWorldPos(m_vR3DCasZone[0], m_vR3DCasZone[2]);
		m_R3DCasZone.SetCustomText("CAS");
		m_R3DCasZone.SetCanBeRemovedByOwner(false);
		m_R3DCasZone.AddMarkerFactionFlags(index);
		mgr.InsertStaticMarker(m_R3DCasZone, true);
	}

	protected int m_iR3DCasAsk;

	void R3D_CasSend(int op, vector point = vector.Zero, R3D_CasOrder settings = null)
	{
		ref R3D_CasOrder request = settings;
		if (!request)
			request = new R3D_CasOrder();
		// the reply comes back with this number: only the one to the last thing asked is shown
		m_iR3DCasAsk = (m_iR3DCasAsk + 1) & 0xFFFF;
		int options = m_iR3DCasAsk << 8;
		if (request.m_bGunsOnly)
			options |= 1;
		if (request.m_bFlyover)
			options |= 2;
		if (Replication.IsServer())
			RpcAsk_R3DCas(op, point, request.m_iTarget, request.m_iHeading, request.m_iEgress, request.m_iPasses, options, request.m_iSmoke);
		else
			Rpc(RpcAsk_R3DCas, op, point, request.m_iTarget, request.m_iHeading, request.m_iEgress, request.m_iPasses, options, request.m_iSmoke);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_R3DCas(int op, vector point, int target, int heading, int egress, int passes, int options, int smoke)
	{
		if (!m_R3DCasLimit)
			m_R3DCasLimit = new R3D_CallLimit(1, 5);
		if (!m_R3DCasLimit.Take(R3D_CasService.Now()))
			return;
		R3D_CasOrder order = new R3D_CasOrder();
		order.m_vPoint = point;
		order.m_iTarget = target;
		order.m_iHeading = heading;
		order.m_iEgress = egress;
		order.m_iPasses = passes;
		order.m_bGunsOnly = (options & 1) != 0;
		order.m_bFlyover = (options & 2) != 0;
		order.m_iSmoke = smoke;
		R3D_CasService service = R3D_CasService.Get();
		int reply = R3D_ECasReply.BLOCKED;
		string text = "CAS service unavailable";
		string aircraftName;
		if (service)
			text = service.Handle(GetPlayerId(), op, order, m_R3DCasPending, reply, aircraftName);
		if (op != R3D_ECasRequest.STATUS)
			Print(string.Format("R3D_CAS %1: %2", GetPlayerId(), text), LogLevel.NORMAL);
		if (GetPlayerId() == SCR_PlayerController.GetLocalPlayerId())
			RpcDo_R3DCas(reply, text, aircraftName, options >> 8);
		else
			Rpc(RpcDo_R3DCas, reply, text, aircraftName, options >> 8);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_R3DCas(int reply, string text, string aircraftName, int ask)
	{
		if (ask != m_iR3DCasAsk)
			return;
		R3D_CasDialog dialog = R3D_CasDialog.GetOpen();
		if (dialog)
			dialog.Receive(reply, text, aircraftName);
		else if (reply == R3D_ECasReply.ERROR || reply == R3D_ECasReply.DANGER)
			R3D_RpcDo_AirResupplyMessage(text);
	}
}

//! A menu entry only. Never register a support order as a voice channel.
class R3D_CasRadioEntry : SCR_VONEntry
{
	override void InitEntry()
	{
		SetCustomLayout("{033302D7C8158EF8}UI/layouts/HUD/VON/VONEntry.layout");
	}

	override string GetDisplayText()
	{
		return "#R3D-CAS_Title";
	}

	// The menu can open before any server reply. All clients load the same aircraft configs.
	protected static R3D_AirSupportAircraft AircraftFor(IEntity user)
	{
		if (!user)
			return null;
		Faction faction = SCR_FactionManager.SGetFaction(user);
		if (!faction)
			return null;
		return R3D_AirSupportCatalog.FindFor(faction.GetFactionKey());
	}

	override void Update()
	{
		SCR_VONEntryComponent segment = SCR_VONEntryComponent.Cast(m_EntryComponent);
		R3D_AirSupportAircraft aircraft = AircraftFor(SCR_PlayerController.GetLocalControlledEntity());
		if (!segment || !aircraft)
			return;
		segment.SetTransceiverText(aircraft.m_sDisplayName);
		segment.SetFrequencyText("CAS");
		segment.SetChannelText(GetDisplayText());
		segment.SetActiveIcon(false);
		segment.SetMuteIcon(false);
		segment.SetPowerIcon(true);
		segment.SetTransceiverOpacity(1);
	}

	static bool Visible()
	{
		IEntity user = SCR_PlayerController.GetLocalControlledEntity();
		return user && R3D_VF17PanelComponent.HasLongRangeRadio(user) && AircraftFor(user);
	}
}

[BaseContainerProps()]
modded class SCR_VONMenu
{
	//! The dead entry the game adds after an odd number of radios (fewer than eight): the only one that makes room, never
	//! another mod's. null: there is none, or others were added and it cannot be told apart.
	static SCR_SelectionMenuEntry R3D_FindFiller(notnull array<ref SCR_SelectionMenuEntry> entries, notnull array<ref SCR_VONEntry> radios)
	{
		if (radios.Count() % 2 == 0 || radios.Count() >= 8 || entries.Count() != radios.Count() + 1)
			return null;
		SCR_SelectionMenuEntry last = entries[entries.Count() - 1];
		if (last.Type() != SCR_VONEntry || last.IsEnabled() || radios.Contains(SCR_VONEntry.Cast(last)))
			return null;
		return last;
	}

	override protected void OnInputOpenMenu(SCR_RadialMenuController controller, bool hasControl)
	{
		bool closing = m_bIsDisabled || m_RadialMenu.IsOpened();
		super.OnInputOpenMenu(controller, hasControl);
		if (closing || !m_RadialMenu || !R3D_CasRadioEntry.Visible())
			return;
		array<ref SCR_SelectionMenuEntry> entries = m_RadialMenu.GetEntries();
		if (entries.IsEmpty())
			return;
		foreach (SCR_SelectionMenuEntry existing : entries)
		{
			if (R3D_CasRadioEntry.Cast(existing))
				return;
		}
		array<ref SCR_VONEntry> radios = {};
		m_VONController.GetVONEntries(radios);
		SCR_SelectionMenuEntry filler = R3D_FindFiller(entries, radios);
		if (filler)
			m_RadialMenu.RemoveEntry(filler);
		R3D_CasRadioEntry support = new R3D_CasRadioEntry();
		support.SetIcon("{FDD5423E69D007F8}UI/Textures/Icons/icons_wrapperUI-128.imageset", "VON_radio");
		AddRadialEntry(support);
		if (m_RadialMenu.GetEntryCount() < 8 && m_RadialMenu.GetEntryCount() % 2 != 0)
		{
			SCR_VONEntry pad = new SCR_VONEntry();
			pad.Enable(false);
			pad.SetIcon("{FDD5423E69D007F8}UI/Textures/Icons/icons_wrapperUI-128.imageset", "VON_radio");
			AddRadialEntry(pad);
		}
	}

	override protected void OnEntryPerformed(SCR_SelectionMenu menu, SCR_SelectionMenuEntry entry)
	{
		if (!R3D_CasRadioEntry.Cast(entry))
		{
			super.OnEntryPerformed(menu, entry);
			return;
		}
		GetGame().GetCallqueue().CallLater(R3D_OpenCas, 1);
	}

	// The wheel can also perform a selection while closing. Wait until that callback finishes.
	protected void R3D_OpenCas()
	{
		if (m_RadialMenu && m_RadialMenu.IsOpened())
			m_RadialMenu.Close();
		R3D_CasDialog.Show();
	}
}

//! The map context wheel supplies a six-digit grid to the same radio form.
modded class SCR_MapRadialUI
{
	protected SCR_SelectionMenuEntry m_R3DCasEntry;

	override protected void OnControllerTakeControl(SCR_RadialMenuController controller)
	{
		super.OnControllerTakeControl(controller);
		m_R3DCasEntry = null;
		if (R3D_CasRadioEntry.Visible())
		{
			m_R3DCasEntry = AddRadialEntry("#R3D-CAS_Title");
			m_R3DCasEntry.SetIcon("{FDD5423E69D007F8}UI/Textures/Icons/icons_wrapperUI-128.imageset", "VON_radio");
		}
	}

	override void OnEntryPerformed(SCR_SelectionMenu menu, SCR_SelectionMenuEntry entry)
	{
		if (!entry || entry != m_R3DCasEntry)
		{
			super.OnEntryPerformed(menu, entry);
			return;
		}
		vector selected = GetMenuWorldPosition();
		GetGame().GetCallqueue().CallLater(R3D_CasDialog.ShowAt, 1, false, selected);
	}
}
