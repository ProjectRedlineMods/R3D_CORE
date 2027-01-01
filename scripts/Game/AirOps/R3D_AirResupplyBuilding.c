//! The resupply radio station compositions players build in Conflict (free-roam building, one per faction)
class R3D_AirResupplyBuildables
{
	protected static ref array<ResourceName> s_aPrefabs;

	//! A mod adds the station compositions of its own factions here: modded class, override, call super first, then insert
	void CollectPrefabs(notnull array<ResourceName> prefabs)
	{
		prefabs.InsertAll(PREFABS);
	}

	static array<ResourceName> GetPrefabs()
	{
		if (!s_aPrefabs)
		{
			s_aPrefabs = {};
			R3D_AirResupplyBuildables buildables = new R3D_AirResupplyBuildables();
			buildables.CollectPrefabs(s_aPrefabs);
		}
		return s_aPrefabs;
	}

	//! Core's own; GetPrefabs has those of other mods as well
	static const ref array<ResourceName> PREFABS = {
		"{76529290D4F621FD}PrefabsEditable/R3D/AirResupply/E_R3D_AirResupplyStation_US.et",
		"{70106EC7E6E1FCD7}PrefabsEditable/R3D/AirResupply/E_R3D_AirResupplyStation_USSR.et",
		"{1EB0ABF3A60E5415}PrefabsEditable/R3D/AirResupply/E_R3D_AirResupplyStation_FIA.et"
	};

	static bool IsStation(ResourceName prefab)
	{
		return GetPrefabs().Contains(prefab);
	}

	//! The server's setting (replicated through Conflict's building manager, so clients' previews agree)
	static bool NeedsDepot()
	{
		if (Replication.IsServer())
		{
			R3D_AirResupplySystem sys = R3D_AirResupplySystem.Get();
			return !sys || sys.GetSettings().m_bNeedSupplyDepot;
		}
		BaseGameMode gm = GetGame().GetGameMode();
		if (!gm)
			return true;
		SCR_CampaignBuildingManagerComponent bm = SCR_CampaignBuildingManagerComponent.Cast(gm.FindComponent(SCR_CampaignBuildingManagerComponent));
		return !bm || bm.R3D_StationNeedsDepot();
	}

	//! Why the station cannot be built at this base ("" if it can): only at a base with a runway (and a supply depot)
	static string WhyNotAt(SCR_MilitaryBaseComponent base)
	{
		if (!base)
			return "#R3D-UI_TheResupplyRadioCanOnlyBeBuiltAtABas";
		if (!R3D_AirResupplySystem.FindAirfieldForBase(base))
			return "#R3D-UI_TheResupplyRadioCanOnlyBeBuiltAtABas2";
		bool needDepot = NeedsDepot();
		if (needDepot && !base.GetServiceByType(SCR_EServicePointType.SUPPLY_DEPOT))
			return "#R3D-UI_BuildASupplyDepotAtThisBaseFirst";
		return "";
	}
}

//! Adds the stations to Conflict's buildable compositions (after the vanilla list, so vanilla prefab ids stay the same).
//! The building editor's list copies this one (SCR_PlaceableEntitiesGameModeRegistry).
modded class SCR_CampaignBuildingManagerComponent
{
	[RplProp()]
	protected bool m_R3D_bStationNeedsDepot = true;

	//! Server: the air resupply settings' supply depot rule, for clients' placement previews
	void R3D_SetStationNeedsDepot(bool need)
	{
		m_R3D_bStationNeedsDepot = need;
		Replication.BumpMe();
	}

	bool R3D_StationNeedsDepot()
	{
		return m_R3D_bStationNeedsDepot;
	}

	override void GetPrefabListFromConfig()
	{
		super.GetPrefabListFromConfig();
		if (!m_aPlaceablePrefabs)
			m_aPlaceablePrefabs = {};
		foreach (ResourceName p : R3D_AirResupplyBuildables.GetPrefabs())
		{
			if (!m_aPlaceablePrefabs.Contains(p))
				m_aPlaceablePrefabs.Insert(p);
		}
	}
}

//! Only at a base with a runway and a supply depot: blocked in the preview, refused by the server
modded class SCR_CampaignBuildingPlacingEditorComponent
{
	override bool CanCreateEntity(out ENotification outNotification = -1, inout SCR_EPreviewState previewStateToShow = SCR_EPreviewState.PLACEABLE, SCR_EditorPreviewParams params = null, int prefabID = -1)
	{
		if (R3D_AirResupplyBuildables.IsStation(GetSelectedPrefab()) && !R3D_StationAllowedHere())
		{
			outNotification = ENotification.EDITOR_PLACING_BLOCKED;
			previewStateToShow = SCR_EPreviewState.BLOCKED;
			return false;
		}
		return super.CanCreateEntity(outNotification, previewStateToShow, params, prefabID);
	}

	override protected bool CanPlaceEntityServer(IEntityComponentSource editableEntitySource, out EEditableEntityBudget blockingBudget, bool updatePreview, bool showNotification, int prefabID = -1, int playerID = -1, SCR_EditorPreviewParams params = null)
	{
		if (prefabID >= 0)
		{
			SCR_PlacingEditorComponentClass prefabData = SCR_PlacingEditorComponentClass.Cast(GetEditorComponentData());
			if (prefabData && R3D_AirResupplyBuildables.IsStation(prefabData.GetPrefab(prefabID)) && !R3D_StationAllowedHere())
			{
				if (playerID > 0)
					R3D_AirResupplySystem.NotifyPlayer(playerID, R3D_StationWhyNot());
				return false;
			}
		}
		return super.CanPlaceEntityServer(editableEntitySource, blockingBudget, updatePreview, showNotification, prefabID, playerID, params);
	}

	protected bool R3D_StationAllowedHere()
	{
		return R3D_StationWhyNot().IsEmpty();
	}

	protected string R3D_StationWhyNot()
	{
		if (!m_Provider)
			return "#R3D-UI_TheResupplyRadioCanOnlyBeBuiltAtABas";
		// the provider is often a separate building table registered to the base, not the base entity itself
		SCR_MilitaryBaseComponent base;
		SCR_CampaignBuildingProviderComponent provider = SCR_CampaignBuildingProviderComponent.Cast(m_Provider.FindComponent(SCR_CampaignBuildingProviderComponent));
		if (provider)
			base = provider.GetCampaignMilitaryBaseComponent();
		if (!base && provider)
			base = provider.GetMilitaryBaseComponent();
		if (!base)
			GetProviderBase(base);
		return R3D_AirResupplyBuildables.WhyNotAt(base);
	}
}

//! An AI-only aircraft (R3D_AutopilotComponent.SetNoBoarding, e.g. a supply flight): players cannot get in, open or
//! close its doors, work its ramp or load cargo into it. Its own crew is seated by script and needs none of these.
class R3D_NoBoarding
{
	static bool Blocks(IEntity actionOwner)
	{
		if (!actionOwner)
			return false;
		IEntity vehicle = SCR_EntityHelper.GetMainParent(actionOwner, true);
		if (!vehicle)
			return false;
		R3D_AutopilotComponent ap = R3D_AutopilotComponent.Cast(vehicle.FindComponent(R3D_AutopilotComponent));
		return ap && ap.IsNoBoarding();
	}
}

modded class SCR_GetInUserAction
{
	[Attribute("0", desc: "Allow this crew station to be boarded while an AI mission reserves the aircraft")]
	protected bool m_bR3DAllowMissionBoarding;

	override bool CanBePerformedScript(IEntity user)
	{
		if (!m_bR3DAllowMissionBoarding && R3D_NoBoarding.Blocks(GetOwner()))
		{
			SetCannotPerformReason("#R3D-UI_AISupplyFlight");
			return false;
		}
		return super.CanBePerformedScript(user);
	}
}

modded class SCR_OpenVehicleDoorUserAction
{
	override bool CanBePerformedScript(IEntity user)
	{
		if (R3D_NoBoarding.Blocks(GetOwner()))
		{
			SetCannotPerformReason("#R3D-UI_AISupplyFlight");
			return false;
		}
		return super.CanBePerformedScript(user);
	}
}

modded class SCR_CloseVehicleDoorUserAction
{
	override bool CanBePerformedScript(IEntity user)
	{
		if (R3D_NoBoarding.Blocks(GetOwner()))
		{
			SetCannotPerformReason("#R3D-UI_AISupplyFlight");
			return false;
		}
		return super.CanBePerformedScript(user);
	}
}
