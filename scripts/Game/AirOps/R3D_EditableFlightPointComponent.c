//! Game Master: a flight point, one thing an AI flight is to do and where (Arma Reforger). Placed with the command bar for the
//! selected aircraft (R3D_FlightCommandAction), it can be moved, set up in its properties, and deleted to call the task off.
//! Placing it orders the flight (R3D_PlannedFlight); with several placed one after another (Ctrl) the last one does.

[ComponentEditorProps(category: "R3D/AirOps", description: "Game master flight point: a task for an AI aircraft")]
class R3D_EditableFlightPointComponentClass : SCR_EditableSystemComponentClass
{
}

class R3D_EditableFlightPointComponent : SCR_EditableSystemComponent
{
	[Attribute("0", UIWidgets.ComboBox, "What the aircraft does here", "", ParamEnumArray.FromEnum(R3D_EFlightTask))]
	protected R3D_EFlightTask m_eTask;

	protected static const float MOVED = 20;	// metres before a moved point makes a new route

	protected ref R3D_FlightTask m_Task;	// server
	protected IEntity m_Aircraft;
	protected R3D_EditableFlightEntryComponent m_Entry;

	[RplProp()]
	protected ResourceName m_sAircraftPrefab;

	//! Every machine
	ResourceName GetAircraftPrefab()
	{
		return m_sAircraftPrefab;
	}

	R3D_EFlightTask GetTask()
	{
		return m_eTask;
	}

	//! Server: height, passes and so on; null for one that belongs to no aircraft
	R3D_FlightTask GetSettings()
	{
		return m_Task;
	}

	IEntity GetAircraft()
	{
		return m_Aircraft;
	}

	//! Server: a setting changed
	void SettingsChanged()
	{
		R3D_PlannedFlight flight = R3D_PlannedFlight.Find(m_Aircraft);
		if (flight && m_Task)
			flight.TaskChanged(m_Task);
	}

	//! Server: the task is done or called off
	void RemoveMarker()
	{
		m_Task = null;
		GetGame().GetCallqueue().Remove(WatchPlace);
		GetGame().GetCallqueue().CallLater(DeleteMarker, 100, false);	// not while the editor is still at work on it
	}

	protected void DeleteMarker()
	{
		if (GetOwner())
			Delete(false);
	}

	//! On the server
	override SCR_EditableEntityComponent EOnEditorPlace(out SCR_EditableEntityComponent parent, SCR_EditableEntityComponent recipient, EEditorPlacingFlags flags, bool isQueue, int playerID = 0)
	{
		R3D_EditableFlightEntryComponent entry = R3D_EditableFlightEntryComponent.Cast(recipient);
		if (entry)
		{
			// for an aircraft that is still to come
			m_sAircraftPrefab = entry.GetAircraftPrefab();
			Replication.BumpMe();
			m_Task = NewTask();
			m_Entry = entry;
			entry.AddTask(m_Task);
			GetGame().GetCallqueue().CallLater(WatchPlace, 1000, true);
			if (!isQueue && !m_Task.IsGround())
				GetGame().GetCallqueue().CallLater(entry.CallIn, 500, false, playerID);
			return this;
		}
		if (!recipient || !R3D_PlannedFlight.CanFly(recipient.GetOwner()))
		{
			RemoveMarker();
			return this;
		}
		m_Aircraft = recipient.GetOwner();
		m_sAircraftPrefab = R3D_FlightProfiles.PrefabOf(m_Aircraft);
		Replication.BumpMe();
		m_Task = NewTask();
		R3D_PlannedFlight flight = R3D_PlannedFlight.FindOrMake(m_Aircraft);
		if (flight.IsUnderWay() && !isQueue && !m_Task.IsGround())
			flight.ClearTasks(true);	// replace the air tasks, keep the chosen destination
		flight.AddTask(m_Task);
		GetGame().GetCallqueue().CallLater(WatchPlace, 1000, true);
		// All ground instructions wait for an air task or an explicit Fly order.
		if (!isQueue && !m_Task.IsGround())
			GetGame().GetCallqueue().CallLater(StartFlight, 500, false, playerID);
		return this;
	}

	protected R3D_FlightTask NewTask()
	{
		R3D_FlightTask t = new R3D_FlightTask();
		t.m_eTask = m_eTask;
		t.m_vPosition = GetOwner().GetOrigin();
		t.m_Point = this;
		return t;
	}

	//! The aircraft it was waiting for has come
	void SetAircraft(IEntity aircraft)
	{
		m_Aircraft = aircraft;
		m_Entry = null;
	}

	protected void StartFlight(int playerId)
	{
		R3D_PlannedFlight flight = R3D_PlannedFlight.Find(m_Aircraft);
		if (!flight || flight.IsUnderWay())
			return;
		string why = flight.Start(playerId);
		if (!why.IsEmpty())
			R3D_AirResupplySystem.NotifyPlayer(playerId, why);
	}

	protected void WatchPlace()
	{
		if (!m_Task || !GetOwner())
			return;
		vector p = GetOwner().GetOrigin();
		float threshold = MOVED;
		if (m_Task.IsGround())
			threshold = 1;
		if (vector.DistanceXZ(p, m_Task.m_vPosition) < threshold)
			return;
		m_Task.m_vPosition = p;
		SettingsChanged();
	}

	override void OnDelete(IEntity owner)
	{
		GetGame().GetCallqueue().Remove(WatchPlace);
		GetGame().GetCallqueue().Remove(StartFlight);
		R3D_PlannedFlight flight = R3D_PlannedFlight.Find(m_Aircraft);
		if (m_Task)
			m_Task.m_Point = null;
		if (flight && m_Task)
			flight.RemoveTask(m_Task);
		else if (m_Entry && m_Task)
			m_Entry.RemoveTask(m_Task);
		m_Task = null;
		super.OnDelete(owner);
	}
}

//! Game Master command bar: a task for the selected aircraft. Click it, then the place. Listed in
//! Prefabs/Editor/Modes/EditorModeEdit.et
[BaseContainerProps(), SCR_BaseContainerCustomTitleUIInfo("m_Info")]
class R3D_FlightCommandAction : SCR_BaseCommandAction
{
	[Attribute("0", UIWidgets.ComboBox, "Shown for aircraft that can do this", "", ParamEnumArray.FromEnum(R3D_EFlightTask))]
	protected R3D_EFlightTask m_eTask;

	protected static ref map<ResourceName, ref R3D_FlightProfile> s_mProfiles = new map<ResourceName, ref R3D_FlightProfile>();

	protected bool Fits(SCR_EditableEntityComponent entity)
	{
		if (!entity)
			return false;
		R3D_EditableFlightEntryComponent entry = R3D_EditableFlightEntryComponent.Cast(entity);
		if (!entry && !R3D_PlannedFlight.CanFly(entity.GetOwner()))
			return false;
		if (entry && (m_eTask == R3D_EFlightTask.TAXI_VIA || m_eTask == R3D_EFlightTask.TAKEOFF_FROM))
			return false;
		if (m_eTask != R3D_EFlightTask.ATTACK && m_eTask != R3D_EFlightTask.DROP_SUPPLIES && m_eTask != R3D_EFlightTask.DROP_WEAPONS && m_eTask != R3D_EFlightTask.DROP_TROOPS)
			return true;
		ResourceName prefab;
		if (entry)
			prefab = entry.GetAircraftPrefab();
		else
			prefab = R3D_FlightProfiles.PrefabOf(entity.GetOwner());
		R3D_FlightProfile profile = s_mProfiles.Get(prefab);
		if (!profile)
		{
			profile = R3D_FlightProfiles.For(prefab);
			s_mProfiles.Set(prefab, profile);
		}
		if (m_eTask == R3D_EFlightTask.ATTACK)
			return profile.m_aAttacks && !profile.m_aAttacks.IsEmpty();
		return profile.m_fDropSpeedKmh > 0 && (entry || entity.GetOwner().FindComponent(R3D_ParatroopDropComponent));
	}

	override protected void FilterEntities(notnull set<SCR_EditableEntityComponent> inEntities, out notnull set<SCR_EditableEntityComponent> outEntities)
	{
		foreach (SCR_EditableEntityComponent entity : inEntities)
		{
			if (Fits(entity))
				outEntities.Insert(entity);
		}
	}

	override bool CanBeShown(SCR_EditableEntityComponent hoveredEntity, notnull set<SCR_EditableEntityComponent> selectedEntities, vector cursorWorldPosition, int flags)
	{
		foreach (SCR_EditableEntityComponent entity : selectedEntities)
		{
			if (Fits(entity))
				return true;
		}
		return false;
	}
}
