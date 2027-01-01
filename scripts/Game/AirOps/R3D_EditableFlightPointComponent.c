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
	protected static ref array<R3D_EditableFlightPointComponent> s_aStations = {};

	protected ref R3D_FlightTask m_Task;	// server
	protected IEntity m_Aircraft;
	protected R3D_EditableFlightEntryComponent m_Entry;
	protected ref array<ref R3D_FlightTask> m_aOrder;	// only on the submitting entry marker

	[RplProp()]
	protected ResourceName m_sAircraftPrefab;

	// The server owns the task. Share the marker settings with all editors, including late joiners.
	[RplProp(onRplName: "UpdateStationMarker")]
	protected float m_fRadius;
	[RplProp()]
	protected float m_fAreaSize;
	[RplProp()]
	protected float m_fSeconds;
	[RplProp()]
	protected float m_fHeight;
	[RplProp()]
	protected float m_fSpeedKmh;
	[RplProp()]
	protected bool m_bEngage;
	[RplProp()]
	protected int m_iSideChoice;

	float GetRadius() { return m_fRadius; }
	float GetAreaSize() { return m_fAreaSize; }
	float GetSeconds() { return m_fSeconds; }
	float GetHeight() { return m_fHeight; }
	float GetSpeedKmh() { return m_fSpeedKmh; }
	bool GetEngage() { return m_bEngage; }
	int GetSideChoice() { return m_iSideChoice; }

	//! Local markers, including replicated ones. The Game Master draws their boundaries.
	static array<R3D_EditableFlightPointComponent> GetStations()
	{
		return s_aStations;
	}

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		UpdateStationMarker();
	}

	//! Only an Attack using a circle has a boundary. A queued marker can change
	//! between aircraft with different profiles before it is submitted.
	protected void UpdateStationMarker()
	{
		bool station = m_eTask == R3D_EFlightTask.ORBIT || m_eTask == R3D_EFlightTask.PATROL || (m_eTask == R3D_EFlightTask.ATTACK && m_fRadius > 0);
		if (station && !s_aStations.Contains(this))
			s_aStations.Insert(this);
		else if (!station && m_eTask == R3D_EFlightTask.ATTACK)
			s_aStations.RemoveItem(this);
	}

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

	//! Server: a queued marker can change aircraft before its entry point calls one in.
	void SetAircraftPrefab(ResourceName prefab)
	{
		if (m_Task && (m_eTask == R3D_EFlightTask.ATTACK || m_eTask == R3D_EFlightTask.ORBIT))
		{
			R3D_FlightProfile profile = R3D_FlightProfiles.For(prefab);
			if (!m_sAircraftPrefab.IsEmpty() && m_sAircraftPrefab != prefab && profile.HasSideOrbit())
			{
				m_Task.m_iAttack = 0;
				m_Task.m_fRadius = profile.m_aSideRadii[0];
			}
			m_Task.ConfigureStation(profile);
		}
		m_sAircraftPrefab = prefab;
		if (m_Task && m_Task.m_bEngage && !CanEngage())
			m_Task.m_bEngage = false;
		PublishSettings();
	}

	bool CanEngage()
	{
		return m_eTask != R3D_EFlightTask.ATTACK && !m_sAircraftPrefab.IsEmpty() && R3D_FlightProfiles.For(m_sAircraftPrefab).CanEngage(m_eTask == R3D_EFlightTask.ORBIT);
	}

	protected void PublishSettings()
	{
		if (m_Task && m_Task.IsStation())
		{
			m_fRadius = m_Task.m_fRadius;
			m_fAreaSize = m_Task.m_fAreaSize;
			m_fSeconds = m_Task.m_fSeconds;
			m_fHeight = m_Task.m_fHeight;
			m_fSpeedKmh = m_Task.m_fSpeedKmh;
			m_bEngage = m_Task.m_bEngage || m_eTask == R3D_EFlightTask.ATTACK;
			m_iSideChoice = m_Task.m_iAttack;
		}
		else if (m_eTask == R3D_EFlightTask.ATTACK)
		{
			m_fRadius = 0;
			m_bEngage = false;
			m_iSideChoice = 0;
		}
		UpdateStationMarker();
		Replication.BumpMe();
	}

	//! Server: a setting changed
	void SettingsChanged(int playerId = 0)
	{
		if (m_Task && m_Task.IsStation())
			PublishSettings();
		R3D_PlannedFlight flight = R3D_PlannedFlight.Find(m_Aircraft);
		if (flight && m_Task)
			flight.TaskChanged(m_Task, playerId);
	}

	//! Server: the task is done or called off
	void RemoveMarker()
	{
		CancelEntry();
		m_Task = null;
		GetGame().GetCallqueue().Remove(StartFlight);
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
			m_Task = NewTask();
			SetAircraftPrefab(entry.GetAircraftPrefab());
			m_Entry = entry;
			entry.AddTask(m_Task);
			GetGame().GetCallqueue().CallLater(WatchPlace, 1000, true);
			if (!isQueue && !m_Task.IsGround())
			{
				m_aOrder = entry.TakeOrder();
				GetGame().GetCallqueue().CallLater(SubmitEntry, 500, false, playerID);
			}
			return this;
		}
		if (!recipient || !R3D_PlannedFlight.CanFly(recipient.GetOwner()))
		{
			R3D_AirResupplySystem.NotifyPlayer(playerID, "Select an available aircraft with a flight autopilot.");
			RemoveMarker();
			return this;
		}
		m_Aircraft = recipient.GetOwner();
		m_Task = NewTask();
		SetAircraftPrefab(R3D_FlightProfiles.PrefabOf(m_Aircraft));
		R3D_PlannedFlight flight = R3D_PlannedFlight.FindOrMake(m_Aircraft);
		string why = flight.PlaceTask(m_Task, isQueue, playerID);
		if (!why.IsEmpty())
		{
			R3D_AirResupplySystem.NotifyPlayer(playerID, why);
			RemoveMarker();
			return this;
		}
		GetGame().GetCallqueue().CallLater(WatchPlace, 1000, true);
		// All ground instructions wait for an air task or an explicit Fly order.
		if (!flight.IsUnderWay() && !isQueue && !m_Task.IsGround())
			GetGame().GetCallqueue().CallLater(StartFlight, 500, false, playerID);
		return this;
	}

	protected void SubmitEntry(int playerId)
	{
		if (!m_Entry || !m_Task || !m_aOrder)
		{
			CancelEntry();
			return;
		}
		array<ref R3D_FlightTask> tasks = m_aOrder;
		m_aOrder = null;
		for (int i = tasks.Count() - 1; i >= 0; i--)
		{
			if (!tasks[i].m_Point)
				tasks.RemoveOrdered(i);
		}
		m_Entry.Submit(tasks, playerId);
	}

	protected void CancelEntry()
	{
		GetGame().GetCallqueue().Remove(SubmitEntry);
		if (!m_aOrder)
			return;
		foreach (R3D_FlightTask task : m_aOrder)
		{
			if (task.m_Point && task.m_Point != this)
				task.m_Point.RemoveMarker();
		}
		m_aOrder = null;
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
		if (!m_Task || !GetOwner() || (!m_Aircraft && !m_Entry))
		{
			RemoveMarker();
			return;
		}
		SyncPosition();
	}

	void SyncPosition()
	{
		if (!m_Task || !GetOwner())
			return;
		vector p = GetOwner().GetOrigin();
		float threshold = MOVED;
		if (m_Task.IsGround() || m_Task.IsStation())
			threshold = 1;
		if (vector.DistanceXZ(p, m_Task.m_vPosition) < threshold)
			return;
		m_Task.m_vPosition = p;
		SettingsChanged();
	}

	override void OnDelete(IEntity owner)
	{
		s_aStations.RemoveItem(this);
		CancelEntry();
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
			return profile.HasSideOrbit() || (profile.m_aAttacks && !profile.m_aAttacks.IsEmpty());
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
