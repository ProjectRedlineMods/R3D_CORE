[ComponentEditorProps(category: "R3D/AirOps", description: "Resupply radio station: players order an airfield supply flight here (R3D_AirResupplySystem)")]
class R3D_AirResupplyStationComponentClass : SCR_MilitaryBaseLogicComponentClass
{
}

//! On the resupply radio station composition. Links to the Conflict base it is built in (SCR_MilitaryBaseLogicComponent)
//! and shows players, through replicated state, whether a supply flight can be ordered, how many supplies it would
//! bring, the time until the next one and the flight under way. Ordering goes through the player's controller
//! (SCR_PlayerController.R3D_RequestAirResupply) to R3D_AirResupplySystem on the server, which checks everything again.
class R3D_AirResupplyStationComponent : SCR_MilitaryBaseLogicComponent
{
	[RplProp()]
	protected int m_iSupplies;			// what a flight ordered now would bring
	[RplProp()]
	protected string m_sBlocked;		// why it cannot be ordered ("" if it can, after the cooldown)
	[RplProp()]
	protected WorldTimestamp m_ReadyAt;	// next flight may be ordered then (server time)
	[RplProp()]
	protected bool m_bHasCooldown;
	[RplProp()]
	protected string m_sFlight;			// the flight under way to this base, for players
	[RplProp()]
	protected string m_sAircraft;
	[RplProp()]
	protected string m_sAirfield;
	[RplProp()]
	protected int m_iMinRank = SCR_ECharacterRank.CAPTAIN;

	protected SCR_CampaignBuildingCompositionComponent m_Composition;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_Composition = SCR_CampaignBuildingCompositionComponent.Cast(owner.FindComponent(SCR_CampaignBuildingCompositionComponent));
	}

	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);
		if (!GetGame().InPlayMode())
			return;
		R3D_AirResupplySystem sys = R3D_AirResupplySystem.Get();
		if (sys)
		{
			sys.RegisterStation(this);
			if (Replication.IsServer())
				ServerRefresh(sys);
		}
	}

	override void OnDelete(IEntity owner)
	{
		R3D_AirResupplySystem sys = R3D_AirResupplySystem.Get();
		if (sys)
			sys.UnregisterStation(this);
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! Built (not just the outline placed): vanilla compositions report it; anything else counts as built
	bool IsBuilt()
	{
		return !m_Composition || m_Composition.IsCompositionSpawned();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: work out the state players see (every 2 s and after an order)
	void ServerRefresh(R3D_AirResupplySystem sys)
	{
		int supplies;
		R3D_AirfieldData af;
		SCR_CampaignMilitaryBaseComponent base;
		R3D_AirResupplyAircraft aircraft;
		string blocked;
		if (!IsBuilt())
			blocked = "Build the station first";
		else
			blocked = sys.CheckStation(this, supplies, af, base, aircraft);
		string flight;
		R3D_AirResupplyFlight f;
		if (base)
			f = sys.FindFlightForBase(base);
		if (f)
			flight = f.Describe();
		WorldTimestamp ready;
		if (base)
			ready = sys.GetReadyAt(base);
		string aircraftName;
		if (aircraft)
			aircraftName = aircraft.m_sDisplayName;
		string afName;
		if (af)
			afName = af.m_sName;
		int minRank = sys.GetSettings().m_iMinRank;

		bool changed = supplies != m_iSupplies || blocked != m_sBlocked || flight != m_sFlight || aircraftName != m_sAircraft || afName != m_sAirfield || minRank != m_iMinRank;
		bool hasReady = ready != null;
		if (hasReady != m_bHasCooldown || (hasReady && (!m_ReadyAt || !ready.Equals(m_ReadyAt))))
			changed = true;
		if (!changed)
			return;
		m_iSupplies = supplies;
		m_sBlocked = blocked;
		m_sFlight = flight;
		m_sAircraft = aircraftName;
		m_sAirfield = afName;
		m_iMinRank = minRank;
		m_bHasCooldown = hasReady;
		if (hasReady)
			m_ReadyAt = ready;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	// What players see (any machine)

	int GetSupplies() { return m_iSupplies; }
	string GetBlockedReason() { return m_sBlocked; }
	string GetFlightStatus() { return m_sFlight; }
	string GetAircraftName() { return m_sAircraft; }
	string GetAirfieldName() { return m_sAirfield; }
	int GetMinRank() { return m_iMinRank; }

	//! Seconds until the next flight may be ordered (0: now)
	float GetCooldownLeft()
	{
		if (!m_bHasCooldown || !m_ReadyAt)
			return 0;
		ChimeraWorld world = ChimeraWorld.CastFrom(GetOwner().GetWorld());
		if (!world)
			return 0;
		WorldTimestamp now = world.GetServerTimestamp();
		if (!now.Less(m_ReadyAt))
			return 0;
		return m_ReadyAt.DiffSeconds(now);
	}

	//! Why a player cannot order now ("" if they can)
	string WhyNot(IEntity user)
	{
		if (!IsBuilt())
			return "Build the station first";
		if (!m_sBlocked.IsEmpty())
			return m_sBlocked;
		float left = GetCooldownLeft();
		if (left > 0)
			return "Next supply flight available in " + R3D_AirResupplySystem.FormatTime(left);
		SCR_ECharacterRank rank = SCR_CharacterRankComponent.GetCharacterRank(user);
		if (rank == SCR_ECharacterRank.INVALID || rank < m_iMinRank || rank > SCR_ECharacterRank.GENERAL)
			return string.Format("Only %1 and above can call in a supply flight", R3D_AirResupplySystem.RankName(m_iMinRank));
		return "";
	}
}
