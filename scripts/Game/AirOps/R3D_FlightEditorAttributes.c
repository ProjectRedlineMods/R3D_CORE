//! Game Master: the properties of an R3D aircraft and of a flight point (Arma Reforger). Listed in
//! Prefabs/Editor/Modes/EditorModeEdit.et

//! Entries made by script, for the aircraft whose properties are open
[BaseContainerProps(), SCR_BaseEditorAttributeCustomTitle()]
class R3D_FlightListEditorAttribute : SCR_BaseFloatValueHolderEditorAttribute
{
	//! One class serves several settings of the same point
	override bool BoolAllowDuplicate()
	{
		return true;
	}

	protected static IEntity EntityOf(Managed item)
	{
		SCR_EditableEntityComponent editable = SCR_EditableEntityComponent.Cast(item);
		if (!editable)
			return null;
		return editable.GetOwner();
	}

	static IEntity AircraftOf(Managed item)
	{
		IEntity owner = EntityOf(item);
		if (!R3D_PlannedFlight.CanFly(owner))
			return null;
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));
		if (damage && damage.GetState() == EDamageState.DESTROYED)
			return null;
		return owner;
	}

	protected void Entry(string name)
	{
		SCR_EditorAttributeFloatStringValueHolder holder = new SCR_EditorAttributeFloatStringValueHolder();
		holder.SetName(name);
		holder.SetFloatValue(m_aValues.Count());
		m_aValues.Insert(holder);
	}

	//! The one opened now; the first of several
	protected static Managed Edited()
	{
		SCR_AttributesManagerEditorComponent manager = SCR_AttributesManagerEditorComponent.Cast(SCR_AttributesManagerEditorComponent.GetInstance(SCR_AttributesManagerEditorComponent));
		array<Managed> items = {};
		if (!manager || manager.GetEditedItems(items) == 0)
			return null;
		return items[0];
	}

	protected static void Refuse(int playerId, string why)
	{
		if (!why.IsEmpty() && playerId > 0)
			R3D_AirResupplySystem.NotifyPlayer(playerId, why);
	}

	protected static SCR_BaseEditorAttributeVar Index(int index)
	{
		return SCR_BaseEditorAttributeVar.CreateInt(index);
	}
}

//! Reuse the game's Vehicle > Fuel slider. It precedes AI flight in the attribute list,
//! and ConfirmEditing sends only changed values, so opening setup never pins the fuel.
modded class SCR_FuelEditorAttribute
{
	protected IEntity GmFuelAircraft(Managed item)
	{
		// The separate fuel provider slider also inherits this class.
		if (Type() != SCR_FuelEditorAttribute)
			return null;
		IEntity aircraft = R3D_FlightListEditorAttribute.AircraftOf(item);
		if (!aircraft || R3D_AirCrew.HasPlayerAboard(aircraft))
			return null;
		// Leave the stock editor behaviour in place on non-GM missions.
		R3D_PlannedFlight flight = R3D_PlannedFlight.Find(aircraft);
		R3D_AutopilotComponent ap = R3D_AutopilotComponent.Cast(aircraft.FindComponent(R3D_AutopilotComponent));
		if ((!flight || !flight.IsUnderWay()) && (ap.IsNoBoarding() || ap.GetMode() != R3D_EAutopilotMode.OFF))
			return null;
		return aircraft;
	}

	override SCR_BaseEditorAttributeVar ReadVariable(Managed item, SCR_AttributesManagerEditorComponent manager)
	{
		IEntity aircraft = GmFuelAircraft(item);
		if (!aircraft)
			return super.ReadVariable(item, manager);
		float share = R3D_AircraftSetup.GetFuel(aircraft);
		if (share < 0)
			return null;
		return SCR_BaseEditorAttributeVar.CreateFloat(Math.Round(share * 100));
	}

	override void WriteVariable(Managed item, SCR_BaseEditorAttributeVar var, SCR_AttributesManagerEditorComponent manager, int playerID)
	{
		IEntity aircraft = GmFuelAircraft(item);
		if (!aircraft)
		{
			super.WriteVariable(item, var, manager, playerID);
			return;
		}
		if (!var)
			return;
		string why = R3D_AircraftSetup.SetFuel(aircraft, var.GetFloat() * 0.01);
		if (!why.IsEmpty() && playerID > 0)
			R3D_AirResupplySystem.NotifyPlayer(playerID, why);
	}
}

[BaseContainerProps(), SCR_BaseEditorAttributeCustomTitle()]
class R3D_LoadoutEditorAttribute : R3D_FlightListEditorAttribute
{
	override int GetEntries(notnull array<ref SCR_BaseEditorAttributeEntry> outEntries)
	{
		m_aValues = {};
		Entry("As it is");
		IEntity aircraft = EntityOf(Edited());
		if (aircraft)
		{
			R3D_FlightProfile profile = R3D_FlightProfiles.For(R3D_FlightProfiles.PrefabOf(aircraft));
			if (profile.m_aLoadouts)
			{
				foreach (R3D_FlightLoadout loadout : profile.m_aLoadouts)
					Entry(loadout.m_sName);
			}
		}
		return super.GetEntries(outEntries);
	}

	override SCR_BaseEditorAttributeVar ReadVariable(Managed item, SCR_AttributesManagerEditorComponent manager)
	{
		IEntity aircraft = AircraftOf(item);
		if (!aircraft)
			return null;
		R3D_FlightProfile profile = R3D_FlightProfiles.For(R3D_FlightProfiles.PrefabOf(aircraft));
		if (!profile.m_aLoadouts || profile.m_aLoadouts.IsEmpty())
			return null;
		return Index(R3D_AircraftSetup.GetLoadout(aircraft, profile) + 1);
	}

	override void WriteVariable(Managed item, SCR_BaseEditorAttributeVar var, SCR_AttributesManagerEditorComponent manager, int playerID)
	{
		IEntity aircraft = AircraftOf(item);
		if (!aircraft || !var || var.GetInt() < 1)
			return;
		R3D_FlightProfile profile = R3D_FlightProfiles.For(R3D_FlightProfiles.PrefabOf(aircraft));
		Refuse(playerID, R3D_AircraftSetup.SetLoadout(aircraft, profile, var.GetInt() - 1));
	}
}

[BaseContainerProps(), SCR_BaseEditorAttributeCustomTitle()]
class R3D_RepairEditorAttribute : R3D_FlightListEditorAttribute
{
	protected static SCR_DamageManagerComponent DamageOf(Managed item)
	{
		IEntity aircraft = AircraftOf(item);
		if (!aircraft)
			return null;
		return SCR_DamageManagerComponent.Cast(aircraft.FindComponent(SCR_DamageManagerComponent));
	}

	override SCR_BaseEditorAttributeVar ReadVariable(Managed item, SCR_AttributesManagerEditorComponent manager)
	{
		SCR_DamageManagerComponent damage = DamageOf(item);
		if (!damage)
			return null;
		return Index(R3D_AircraftSetup.GetRepair(damage));
	}

	override void WriteVariable(Managed item, SCR_BaseEditorAttributeVar var, SCR_AttributesManagerEditorComponent manager, int playerID)
	{
		SCR_DamageManagerComponent damage = DamageOf(item);
		if (damage && var)
			R3D_AircraftSetup.SetRepair(damage, var.GetInt());
	}
}

[BaseContainerProps(), SCR_BaseEditorAttributeCustomTitle()]
class R3D_CrewEditorAttribute : R3D_FlightListEditorAttribute
{
	override SCR_BaseEditorAttributeVar ReadVariable(Managed item, SCR_AttributesManagerEditorComponent manager)
	{
		IEntity aircraft = AircraftOf(item);
		if (!aircraft)
			return null;
		return Index(R3D_AircraftSetup.GetCrew(aircraft));
	}

	override void WriteVariable(Managed item, SCR_BaseEditorAttributeVar var, SCR_AttributesManagerEditorComponent manager, int playerID)
	{
		IEntity aircraft = AircraftOf(item);
		if (!aircraft || !var)
			return;
		R3D_FlightProfile profile = R3D_FlightProfiles.For(R3D_FlightProfiles.PrefabOf(aircraft));
		string faction = R3D_PlannedFlight.SideOf(aircraft);
		if (faction.IsEmpty())
			faction = profile.m_sFaction;
		Refuse(playerID, R3D_AircraftSetup.SetCrew(aircraft, profile, var.GetInt(), faction));
	}
}

//! Waits / flies its points / comes home
[BaseContainerProps(), SCR_BaseEditorAttributeCustomTitle()]
class R3D_FlightOrderEditorAttribute : R3D_FlightListEditorAttribute
{
	override SCR_BaseEditorAttributeVar ReadVariable(Managed item, SCR_AttributesManagerEditorComponent manager)
	{
		IEntity aircraft = AircraftOf(item);
		if (!aircraft)
			return null;
		R3D_PlannedFlight flight = R3D_PlannedFlight.Find(aircraft);
		if (!flight || flight.HasPending())
			return Index(0);
		if (flight.GetState() == R3D_EFlightState.OUTBOUND)
			return Index(1);
		if (flight.GetState() == R3D_EFlightState.RETURNING)
			return Index(2);
		return Index(0);
	}

	override void WriteVariable(Managed item, SCR_BaseEditorAttributeVar var, SCR_AttributesManagerEditorComponent manager, int playerID)
	{
		IEntity aircraft = AircraftOf(item);
		if (!aircraft || !var)
			return;
		R3D_PlannedFlight flight = R3D_PlannedFlight.Find(aircraft);
		if (var.GetInt() == 1)
		{
			if (!flight)
				Refuse(playerID, "Give it a task first: the aircraft's buttons on the command bar");
			else if (!flight.IsUnderWay())
				Refuse(playerID, flight.Start(playerID));
			else
				flight.SubmitPoints(playerID, false);
		}
		else if (var.GetInt() == 2 && flight && flight.GetState() == R3D_EFlightState.OUTBOUND)
			flight.Recall();
	}
}

enum R3D_EFlightSetting
{
	HEIGHT,		//!< metres above the ground
	SPEED,		//!< km/h
	PASSES,
	MINUTES,
	HEADING,	//!< of the run
	TARGET,
	WEAPON,
	RADIUS,		//!< Loiter, metres
	AREA_SIZE,	//!< Patrol, length of one side in metres
	ENGAGE
}

//! One setting of a flight point. The entries' values are what is set, except TARGET (R3D_EAirAttackTarget, -1 as the
//! aircraft does it) and WEAPON (the aircraft's own attacks)
[BaseContainerProps(), SCR_BaseEditorAttributeCustomTitle()]
class R3D_FlightPointEditorAttribute : R3D_FlightListEditorAttribute
{
	[Attribute("0", UIWidgets.ComboBox, "Setting", "", ParamEnumArray.FromEnum(R3D_EFlightSetting))]
	protected R3D_EFlightSetting m_eSetting;

	// Spinbox entries keep a weak reference to the supplied array. Keep the
	// profile radii separate so no other aircraft inherits these choices.
	protected ref array<ref SCR_EditorAttributeFloatStringValueHolder> m_aSideRadii;

	protected static R3D_EditableFlightPointComponent PointOf(Managed item)
	{
		return R3D_EditableFlightPointComponent.Cast(item);
	}

	protected bool Fits(notnull R3D_EditableFlightPointComponent point)
	{
		R3D_EFlightTask task = point.GetTask();
		if (task == R3D_EFlightTask.TAXI_VIA || task == R3D_EFlightTask.TAKEOFF_FROM)
			return false;
		if (task == R3D_EFlightTask.PARK)
			return m_eSetting == R3D_EFlightSetting.HEADING;
		R3D_FlightTask settings = point.GetSettings();
		bool attack = task == R3D_EFlightTask.ATTACK && !settings.m_SideProfile;
		switch (m_eSetting)
		{
			case R3D_EFlightSetting.PASSES: return attack;
			case R3D_EFlightSetting.TARGET: return attack;
			case R3D_EFlightSetting.WEAPON: return attack || settings.m_SideProfile;
			case R3D_EFlightSetting.MINUTES: return settings.IsStation();
			case R3D_EFlightSetting.RADIUS: return settings.IsCircle();
			case R3D_EFlightSetting.AREA_SIZE: return task == R3D_EFlightTask.PATROL;
			case R3D_EFlightSetting.ENGAGE: return settings.IsStation() && point.CanEngage();
			case R3D_EFlightSetting.HEADING: return attack || task == R3D_EFlightTask.DROP_SUPPLIES || task == R3D_EFlightTask.DROP_WEAPONS || task == R3D_EFlightTask.DROP_TROOPS;
		}
		return !attack;
	}

	override int GetEntries(notnull array<ref SCR_BaseEditorAttributeEntry> outEntries)
	{
		if (m_eSetting != R3D_EFlightSetting.WEAPON && m_eSetting != R3D_EFlightSetting.RADIUS)
			return super.GetEntries(outEntries);
		R3D_EditableFlightPointComponent point = PointOf(Edited());
		R3D_FlightProfile profile;
		if (point)
			profile = R3D_FlightProfiles.For(point.GetAircraftPrefab());
		if (m_eSetting == R3D_EFlightSetting.RADIUS && profile && profile.HasSideOrbit())
		{
			m_aSideRadii = {};
			foreach (float radius : profile.m_aSideRadii)
			{
				SCR_EditorAttributeFloatStringValueHolder holder = new SCR_EditorAttributeFloatStringValueHolder();
				holder.SetName(string.Format("%1 m", Math.Round(radius)));
				holder.SetFloatValue(radius);
				m_aSideRadii.Insert(holder);
			}
			outEntries.Insert(new SCR_BaseEditorAttributeFloatStringValues(m_aSideRadii));
			return outEntries.Count();
		}
		if (m_eSetting == R3D_EFlightSetting.WEAPON)
		{
			m_aValues = {};
			if (profile && profile.HasSideOrbit())
			{
				foreach (R3D_FlightSideOption choice : profile.m_aSideOptions)
					Entry(choice.m_sName);
			}
			else if (profile && profile.m_aAttacks)
			{
				foreach (R3D_FlightAttack attack : profile.m_aAttacks)
					Entry(attack.m_sName);
			}
			if (m_aValues.IsEmpty())
				Entry("As usual");
		}
		return super.GetEntries(outEntries);
	}

	override SCR_BaseEditorAttributeVar ReadVariable(Managed item, SCR_AttributesManagerEditorComponent manager)
	{
		R3D_EditableFlightPointComponent point = PointOf(item);
		if (!point || !point.GetSettings() || !Fits(point))
			return null;
		R3D_FlightTask t = point.GetSettings();
		if (m_eSetting == R3D_EFlightSetting.WEAPON)
			return Index(t.m_iAttack);
		if (m_eSetting == R3D_EFlightSetting.RADIUS && t.m_SideProfile)
			return Index(Math.Max(t.m_SideProfile.m_aSideRadii.Find(t.m_fRadius), 0));
		return Index(Math.Max(ConvertValueToIndex(Value(t)), 0));
	}

	protected float Value(notnull R3D_FlightTask t)
	{
		switch (m_eSetting)
		{
			case R3D_EFlightSetting.HEIGHT: return t.m_fHeight;
			case R3D_EFlightSetting.SPEED: return t.m_fSpeedKmh;
			case R3D_EFlightSetting.PASSES: return t.m_iPasses;
			case R3D_EFlightSetting.MINUTES: return t.m_fSeconds / 60;
			case R3D_EFlightSetting.RADIUS: return t.m_fRadius;
			case R3D_EFlightSetting.AREA_SIZE: return t.m_fAreaSize;
			case R3D_EFlightSetting.ENGAGE:
				if (t.m_bEngage)
					return 1;
				return 0;
			case R3D_EFlightSetting.HEADING: return t.m_fHeading;
			case R3D_EFlightSetting.TARGET: return t.m_iTarget;
		}
		return 0;
	}

	override void WriteVariable(Managed item, SCR_BaseEditorAttributeVar var, SCR_AttributesManagerEditorComponent manager, int playerID)
	{
		R3D_EditableFlightPointComponent point = PointOf(item);
		if (!point || !var || !point.GetSettings() || !Fits(point))
			return;
		R3D_FlightTask t = point.GetSettings();
		float value;
		if (m_eSetting == R3D_EFlightSetting.WEAPON)
		{
			if (t.m_SideProfile && !t.m_SideProfile.m_aSideOptions.IsIndexValid(var.GetInt()))
				return;
			if (t.m_iAttack == var.GetInt())
				return;
			t.m_iAttack = var.GetInt();
			point.SettingsChanged(playerID);
			return;
		}
		if (m_eSetting == R3D_EFlightSetting.RADIUS && t.m_SideProfile)
		{
			if (!t.m_SideProfile.m_aSideRadii.IsIndexValid(var.GetInt()))
				return;
			value = t.m_SideProfile.m_aSideRadii[var.GetInt()];
		}
		else if (!ConvertIndexToValue(var.GetInt(), value))
			return;
		if (value == Value(t))
			return;
		switch (m_eSetting)
		{
			case R3D_EFlightSetting.HEIGHT: t.m_fHeight = value; break;
			case R3D_EFlightSetting.SPEED: t.m_fSpeedKmh = value; break;
			case R3D_EFlightSetting.PASSES: t.m_iPasses = value; break;
			case R3D_EFlightSetting.MINUTES: t.m_fSeconds = value * 60; break;
			case R3D_EFlightSetting.RADIUS: t.m_fRadius = value; break;
			case R3D_EFlightSetting.AREA_SIZE: t.m_fAreaSize = value; break;
			case R3D_EFlightSetting.ENGAGE: t.m_bEngage = value == 1; break;
			case R3D_EFlightSetting.HEADING: t.m_fHeading = value; break;
			case R3D_EFlightSetting.TARGET: t.m_iTarget = value; break;
		}
		point.SettingsChanged(playerID);
	}
}

enum R3D_EFlightEntrySetting
{
	AIRCRAFT,
	LOADOUT,
	SIDE,
	DISTANCE,	//!< km
	HEIGHT		//!< metres
}

//! One setting of an entry point
[BaseContainerProps(), SCR_BaseEditorAttributeCustomTitle()]
class R3D_FlightEntryEditorAttribute : R3D_FlightListEditorAttribute
{
	[Attribute("0", UIWidgets.ComboBox, "Setting", "", ParamEnumArray.FromEnum(R3D_EFlightEntrySetting))]
	protected R3D_EFlightEntrySetting m_eSetting;

	protected static void GetSides(notnull array<string> keys)
	{
		keys.Clear();
		array<Faction> factions = {};
		if (!GetGame().GetFactionManager())
			return;
		GetGame().GetFactionManager().GetFactionsList(factions);
		foreach (Faction faction : factions)
		{
			SCR_Faction side = SCR_Faction.Cast(faction);
			if (side && side.IsPlayable())
				keys.Insert(side.GetFactionKey());
		}
	}

	override int GetEntries(notnull array<ref SCR_BaseEditorAttributeEntry> outEntries)
	{
		if (m_eSetting == R3D_EFlightEntrySetting.DISTANCE || m_eSetting == R3D_EFlightEntrySetting.HEIGHT)
			return super.GetEntries(outEntries);
		m_aValues = {};
		if (m_eSetting == R3D_EFlightEntrySetting.AIRCRAFT)
		{
			array<ResourceName> all = {};
			R3D_FlightProfiles.GetAircraft(all);
			foreach (ResourceName prefab : all)
				Entry(R3D_FlightProfiles.For(prefab).m_sDisplayName);
		}
		else if (m_eSetting == R3D_EFlightEntrySetting.SIDE)
		{
			Entry("As usual");
			array<string> keys = {};
			GetSides(keys);
			foreach (string key : keys)
				Entry(key);
		}
		else
		{
			Entry("As usual");
			R3D_EditableFlightEntryComponent entry = R3D_EditableFlightEntryComponent.Cast(Edited());
			if (entry)
			{
				R3D_FlightProfile profile = R3D_FlightProfiles.For(entry.GetAircraftPrefab());
				if (profile.m_aLoadouts)
				{
					foreach (R3D_FlightLoadout loadout : profile.m_aLoadouts)
						Entry(loadout.m_sName);
				}
			}
		}
		return super.GetEntries(outEntries);
	}

	override SCR_BaseEditorAttributeVar ReadVariable(Managed item, SCR_AttributesManagerEditorComponent manager)
	{
		R3D_EditableFlightEntryComponent entry = R3D_EditableFlightEntryComponent.Cast(item);
		if (!entry)
			return null;
		switch (m_eSetting)
		{
			case R3D_EFlightEntrySetting.AIRCRAFT: return Index(entry.GetAircraftIndex());
			case R3D_EFlightEntrySetting.DISTANCE: return Index(Math.Max(ConvertValueToIndex(entry.GetDistanceKm()), 0));
			case R3D_EFlightEntrySetting.HEIGHT: return Index(Math.Max(ConvertValueToIndex(entry.GetHeight()), 0));
			case R3D_EFlightEntrySetting.LOADOUT:
				R3D_FlightProfile profile = R3D_FlightProfiles.For(entry.GetAircraftPrefab());
				if (!profile.m_aLoadouts || profile.m_aLoadouts.IsEmpty())
					return null;
				return Index(entry.GetLoadout() + 1);
		}
		array<string> keys = {};
		GetSides(keys);
		return Index(keys.Find(entry.GetSide()) + 1);
	}

	override void WriteVariable(Managed item, SCR_BaseEditorAttributeVar var, SCR_AttributesManagerEditorComponent manager, int playerID)
	{
		R3D_EditableFlightEntryComponent entry = R3D_EditableFlightEntryComponent.Cast(item);
		if (!entry || !var)
			return;
		int aircraft = entry.GetAircraftIndex();
		int loadout = entry.GetLoadout();
		string side = entry.GetSide();
		float distance = entry.GetDistanceKm();
		float height = entry.GetHeight();
		switch (m_eSetting)
		{
			case R3D_EFlightEntrySetting.AIRCRAFT: aircraft = var.GetInt(); break;
			case R3D_EFlightEntrySetting.LOADOUT: loadout = var.GetInt() - 1; break;
			case R3D_EFlightEntrySetting.DISTANCE: ConvertIndexToValue(var.GetInt(), distance); break;
			case R3D_EFlightEntrySetting.HEIGHT: ConvertIndexToValue(var.GetInt(), height); break;
			case R3D_EFlightEntrySetting.SIDE:
				array<string> keys = {};
				GetSides(keys);
				side = "";
				if (keys.IsIndexValid(var.GetInt() - 1))
					side = keys[var.GetInt() - 1];
				break;
		}
		entry.Set(aircraft, loadout, side, distance, height);
	}
}
