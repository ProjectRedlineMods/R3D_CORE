//! The VF-17 marker panel for supply drops and paradrops (R3D_AirDropSystem), Arma Reforger.
//! A folded panel is an inventory item (R3D_VF17Panel_Item.et). Dropped on the ground, a player of the required rank lays it
//! out (R3D_LayOutVF17PanelAction): it becomes the laid-out panel (R3D_VF17Panel.et, this component), which belongs to
//! their faction and removes itself after its lifetime. At the laid-out panel, a player of that rank and faction
//! with a long-range (backpack) radio calls in a drop (R3D_RequestAirDropAction).

[ComponentEditorProps(category: "R3D/AirOps", description: "Laid-out VF-17 marker panel: supply drops and paradrops are called in here (R3D_AirDropSystem)")]
class R3D_VF17PanelComponentClass : ScriptComponentClass
{
}

class R3D_VF17PanelComponent : ScriptComponent
{
	[RplProp()]
	protected string m_sFaction;					// the faction that laid it out
	[RplProp()]
	protected int m_iMinRank = SCR_ECharacterRank.LIEUTENANT;
	[RplProp()]
	protected float m_fRange = 10;
	// per R3D_EAirDropKind: why the faction cannot have one ("" if it can), one under way, next one allowed then
	[RplProp()]
	protected string m_sSupplyBlocked;
	[RplProp()]
	protected string m_sParaBlocked;
	[RplProp()]
	protected bool m_bSupplyFlight;
	[RplProp()]
	protected bool m_bParaFlight;
	[RplProp()]
	protected bool m_bSupplyCooldown;
	[RplProp()]
	protected bool m_bParaCooldown;
	[RplProp()]
	protected WorldTimestamp m_SupplyReadyAt;
	[RplProp()]
	protected WorldTimestamp m_ParaReadyAt;

	protected bool m_bRemoving;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		SetEventMask(owner, EntityEvent.INIT);
	}

	override void EOnInit(IEntity owner)
	{
		if (!GetGame().InPlayMode())
			return;
		R3D_AirDropSystem sys = R3D_AirDropSystem.Get();
		if (!sys)
			return;
		sys.RegisterPanel(this);
		if (Replication.IsServer())
		{
			R3D_AirDropSettings st = sys.GetSettings();
			m_iMinRank = st.m_iMinRank;
			m_fRange = st.m_fRequestRange;
			GetGame().GetCallqueue().CallLater(Remove, Math.Max(st.m_iPanelLifetimeSeconds, 30) * 1000);
			Replication.BumpMe();
		}
	}

	override void OnDelete(IEntity owner)
	{
		GetGame().GetCallqueue().Remove(Remove);
		R3D_AirDropSystem sys = R3D_AirDropSystem.Get();
		if (sys)
			sys.UnregisterPanel(this);
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: who it belongs to (set when it is laid out)
	void SetFaction(string factionKey)
	{
		m_sFaction = factionKey;
		R3D_AirDropSystem sys = R3D_AirDropSystem.Get();
		if (sys)
			ServerRefresh(sys);
		Replication.BumpMe();
	}

	string GetFactionKey()
	{
		return m_sFaction;
	}

	bool IsLaidOut()
	{
		return !m_bRemoving;
	}

	//! Server: what the players of its faction need to see
	void ServerRefresh(R3D_AirDropSystem sys)
	{
		R3D_AirDropSettings st = sys.GetSettings();
		R3D_AirDropFlight f = sys.FindFlight(m_sFaction, R3D_EAirDropKind.SUPPLY);
		bool supplyFlight = f && !f.IsOver();
		f = sys.FindFlight(m_sFaction, R3D_EAirDropKind.PARA);
		bool paraFlight = f && !f.IsOver();
		string supplyBlocked, paraBlocked;
		if (!supplyFlight)
			supplyBlocked = sys.FactionBlocked(m_sFaction, R3D_EAirDropKind.SUPPLY);
		if (!paraFlight)
			paraBlocked = sys.FactionBlocked(m_sFaction, R3D_EAirDropKind.PARA);
		WorldTimestamp supplyReady = sys.GetReadyAt(m_sFaction, R3D_EAirDropKind.SUPPLY);
		WorldTimestamp paraReady = sys.GetReadyAt(m_sFaction, R3D_EAirDropKind.PARA);
		// replicate only what changed (every panel is refreshed every 2 s)
		bool changed = supplyFlight != m_bSupplyFlight || paraFlight != m_bParaFlight || supplyBlocked != m_sSupplyBlocked
			|| paraBlocked != m_sParaBlocked || (supplyReady != null) != m_bSupplyCooldown || (paraReady != null) != m_bParaCooldown
			|| (supplyReady && m_SupplyReadyAt && !supplyReady.Equals(m_SupplyReadyAt)) || (paraReady && m_ParaReadyAt && !paraReady.Equals(m_ParaReadyAt))
			|| st.m_iMinRank != m_iMinRank || st.m_fRequestRange != m_fRange;
		if (!changed)
			return;
		m_bSupplyFlight = supplyFlight;
		m_bParaFlight = paraFlight;
		m_sSupplyBlocked = supplyBlocked;
		m_sParaBlocked = paraBlocked;
		m_SupplyReadyAt = supplyReady;
		m_ParaReadyAt = paraReady;
		m_bSupplyCooldown = supplyReady != null;
		m_bParaCooldown = paraReady != null;
		m_iMinRank = st.m_iMinRank;
		m_fRange = st.m_fRequestRange;
		Replication.BumpMe();
	}

	//! Server: a flight for this panel started or ended
	void SetFlight(R3D_EAirDropKind kind, bool active)
	{
		if (kind == R3D_EAirDropKind.PARA)
			m_bParaFlight = active;
		else
			m_bSupplyFlight = active;
		Replication.BumpMe();
	}

	//! Server: the drop is down: the panel goes a little later
	void DropDone()
	{
		GetGame().GetCallqueue().Remove(Remove);
		GetGame().GetCallqueue().CallLater(Remove, 120 * 1000);
	}

	protected void Remove()
	{
		if (m_bRemoving)
			return;
		// a drop still flying to this panel: keep it until that one has dropped
		R3D_AirDropSystem sys = R3D_AirDropSystem.Get();
		if (sys && sys.HasFlightTo(this))
		{
			GetGame().GetCallqueue().CallLater(Remove, 30 * 1000);
			return;
		}
		m_bRemoving = true;
		SCR_EntityHelper.DeleteEntityAndChildren(GetOwner());
	}

	//------------------------------------------------------------------------------------------------
	float GetCooldownLeft(R3D_EAirDropKind kind)
	{
		WorldTimestamp ready = m_SupplyReadyAt;
		bool has = m_bSupplyCooldown;
		if (kind == R3D_EAirDropKind.PARA)
		{
			ready = m_ParaReadyAt;
			has = m_bParaCooldown;
		}
		if (!has || !ready)
			return 0;
		ChimeraWorld world = ChimeraWorld.CastFrom(GetOwner().GetWorld());
		if (!world)
			return 0;
		WorldTimestamp now = world.GetServerTimestamp();
		if (!now.Less(ready))
			return 0;
		return ready.DiffSeconds(now);
	}

	//! Why this character cannot call in a drop of this kind here now ("" if they can). Server and clients: from the
	//! replicated state; the server refreshes it before it checks a request.
	string WhyNot(IEntity user, R3D_EAirDropKind kind)
	{
		if (!R3D_CrewAccess.IsFit(user) || !IsLaidOut())
			return "Not available";
		Faction faction = SCR_FactionManager.SGetFaction(user);
		if (!faction || faction.GetFactionKey() != m_sFaction)
			return "Another faction's panel";
		if (vector.Distance(user.GetOrigin(), GetOwner().GetOrigin()) > m_fRange)
			return "Too far from the panel";
		string name = R3D_AirDropSystem.KindName(kind);
		if (!RankAllows(user, m_iMinRank))
			return string.Format("Only %1 and above can call in a %2", R3D_AirResupplySystem.RankName(m_iMinRank), name);
		if (!HasLongRangeRadio(user))
			return "You need a long-range radio (backpack radio)";
		bool flight = m_bSupplyFlight;
		string blocked = m_sSupplyBlocked;
		if (kind == R3D_EAirDropKind.PARA)
		{
			flight = m_bParaFlight;
			blocked = m_sParaBlocked;
		}
		if (flight)
			return string.Format("A %1 is already on the way", name);
		if (!blocked.IsEmpty())
			return blocked;
		float left = GetCooldownLeft(kind);
		if (left > 0)
			return string.Format("Next %1 available in %2", name, R3D_AirResupplySystem.FormatTime(left));
		return "";
	}

	//------------------------------------------------------------------------------------------------
	static bool RankAllows(IEntity user, int minRank)
	{
		SCR_ECharacterRank rank = SCR_CharacterRankComponent.GetCharacterRank(user);
		return rank != SCR_ECharacterRank.INVALID && rank >= minRank && rank <= SCR_ECharacterRank.GENERAL;
	}

	//! A backpack radio carried (the handheld squad radio, EGadgetType.RADIO, does not count)
	static bool HasLongRangeRadio(IEntity user)
	{
		SCR_GadgetManagerComponent gm = SCR_GadgetManagerComponent.GetGadgetManager(user);
		return gm && gm.GetGadgetByType(EGadgetType.RADIO_BACKPACK);
	}
}

//------------------------------------------------------------------------------------------------
//! On the laid-out panel: "Request supply drop" / "Request weapons drop" / "Request paradrop". Runs on the server (the request) and on the
//! caller's machine; the server checks everything again and answers the caller.
class R3D_RequestAirDropAction : ScriptedUserAction
{
	[Attribute("0", UIWidgets.ComboBox, "What is called in", enums: ParamEnumArray.FromEnum(R3D_EAirDropKind))]
	protected R3D_EAirDropKind m_eKind;

	protected R3D_VF17PanelComponent m_Panel;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Panel = R3D_VF17PanelComponent.Cast(pOwnerEntity.FindComponent(R3D_VF17PanelComponent));
	}

	override bool GetActionNameScript(out string outName)
	{
		if (m_eKind == R3D_EAirDropKind.PARA)
			outName = "Request paradrop";
		else if (m_eKind == R3D_EAirDropKind.ARMS)
			outName = "Request weapons drop";
		else
			outName = "Request supply drop";
		return true;
	}

	override bool CanBeShownScript(IEntity user)
	{
		if (!m_Panel)
			return false;
		Faction faction = SCR_FactionManager.SGetFaction(user);
		if (!faction || faction.GetFactionKey() != m_Panel.GetFactionKey())
			return false;
		return m_eKind != R3D_EAirDropKind.ARMS || !R3D_AirDropCatalog.PalletFor(faction.GetFactionKey(), true).IsEmpty();
	}

	override bool CanBePerformedScript(IEntity user)
	{
		if (!m_Panel)
			return false;
		string why = m_Panel.WhyNot(user, m_eKind);
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}

	//! The server does the work and answers the caller; nothing to show on other machines
	override bool CanBroadcastScript()
	{
		return false;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!Replication.IsServer() || !m_Panel)
			return;
		R3D_AirDropSystem sys = R3D_AirDropSystem.Get();
		int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(pUserEntity);
		if (!sys || playerId <= 0)
			return;
		string why = sys.Request(playerId, m_Panel, m_eKind);
		if (!why.IsEmpty())
			R3D_AirResupplySystem.NotifyPlayer(playerId, string.Format("No %1: %2", R3D_AirDropSystem.KindName(m_eKind), why));
	}
}

//------------------------------------------------------------------------------------------------
//! The folded item needs the server's rank before any laid-out panel exists.
modded class SCR_BaseGameMode
{
	[RplProp()]
	protected int m_iR3DAirDropMinRank = int.MAX;

	void R3D_SetAirDropMinRank(int rank)
	{
		if (m_iR3DAirDropMinRank == rank)
			return;
		m_iR3DAirDropMinRank = rank;
		Replication.BumpMe();
	}

	int R3D_GetAirDropMinRank()
	{
		return m_iR3DAirDropMinRank;
	}
}

//! On the folded panel item: "Lay out VF-17 panel" where it lies on the ground. The server
//! replaces it with the laid-out panel of the user's faction, facing the way the user faces.
class R3D_LayOutVF17PanelAction : ScriptedUserAction
{
	[Attribute("{4C054274FD87AEF5}Prefabs/Props/R3D/AirDrop/R3D_VF17Panel.et", UIWidgets.ResourcePickerThumbnail, "The laid-out panel", "et")]
	protected ResourceName m_sPanelPrefab;

	override bool CanBeShownScript(IEntity user)
	{
		// only where it lies on the ground, not in a storage
		InventoryItemComponent item = InventoryItemComponent.Cast(GetOwner().FindComponent(InventoryItemComponent));
		return !item || !item.GetParentSlot();
	}

	protected int MinRank()
	{
		if (Replication.IsServer())
		{
			R3D_AirDropSystem sys = R3D_AirDropSystem.Get();
			if (sys)
				return sys.GetSettings().m_iMinRank;
		}
		SCR_BaseGameMode mode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (mode)
			return mode.R3D_GetAirDropMinRank();
		return int.MAX;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		int minRank = MinRank();
		if (minRank == int.MAX)
			return false;
		if (!R3D_VF17PanelComponent.RankAllows(user, minRank))
		{
			SetCannotPerformReason(string.Format("Only %1 and above", R3D_AirResupplySystem.RankName(minRank)));
			return false;
		}
		if (!SCR_FactionManager.SGetFaction(user))
		{
			SetCannotPerformReason("No faction");
			return false;
		}
		return true;
	}

	override bool CanBroadcastScript()
	{
		return false;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!Replication.IsServer() || !R3D_CrewAccess.IsFit(pUserEntity))
			return;
		Faction faction = SCR_FactionManager.SGetFaction(pUserEntity);
		if (!faction || !R3D_VF17PanelComponent.RankAllows(pUserEntity, MinRank()))
			return;
		// still on the ground (not picked up in the meantime)
		InventoryItemComponent item = InventoryItemComponent.Cast(pOwnerEntity.FindComponent(InventoryItemComponent));
		if (item && item.GetParentSlot())
			return;
		Resource res = Resource.Load(m_sPanelPrefab);
		if (!res || !res.IsValid())
			return;
		vector p = pOwnerEntity.GetOrigin();
		p[1] = pOwnerEntity.GetWorld().GetSurfaceY(p[0], p[2]);
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		Math3D.AnglesToMatrix(Vector(pUserEntity.GetYawPitchRoll()[0], 0, 0), sp.Transform);
		sp.Transform[3] = p;
		SCR_TerrainHelper.OrientToTerrain(sp.Transform, pOwnerEntity.GetWorld());
		sp.Transform[3] = sp.Transform[3] + sp.Transform[1] * 0.05;	// just clear of the ground, which pokes through a flat sheet
		IEntity panel = GetGame().SpawnEntityPrefab(res, pOwnerEntity.GetWorld(), sp);
		if (!panel)
			return;
		R3D_VF17PanelComponent pc = R3D_VF17PanelComponent.Cast(panel.FindComponent(R3D_VF17PanelComponent));
		if (pc)
			pc.SetFaction(faction.GetFactionKey());
		int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(pUserEntity);
		Print(string.Format("R3D_AirDrop: player %1 laid out a VF-17 panel for %2 at %3", playerId, faction.GetFactionKey(), p), LogLevel.NORMAL);
		SCR_EntityHelper.DeleteEntityAndChildren(pOwnerEntity);
	}
}
