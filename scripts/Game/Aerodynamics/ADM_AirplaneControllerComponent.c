class ADM_AirplaneControllerComponentClass : CarControllerComponentClass
{
}

/*!
	Class responsible for game airplane.
	It connects all airplane components together and handles all comunication between them.
*/
class ADM_AirplaneControllerComponent: CarControllerComponent
{
	[RplProp()] 
	protected bool m_bIsEngineOn = false; //Set the engine to be off by default
	
	[RplProp()] 
	protected bool m_bIsAPUOn = false;
	
	[RplProp()] 
	protected bool m_bIsPowerOn = false;
	
	[RplProp()] 
	protected bool m_bGearDeployed = true; // true = deployed, false = retracted

	//! Signals set through Rpc_Server_SetSignalValue (cockpit toggles: canopy, HUD stow), replicated by name. A signal the
	//! vehicle's anim graph binds (AnimVariables) already exists as a local signal, for which AddOrFindMPSignal returns -1:
	//! it was neither set nor replicated. Every machine now applies these values to its own signal.
	protected static const int MAX_SET_SIGNALS = 256;	// every one of them goes to every player with each switch thrown
	[RplProp(onRplName: "OnSetSignalsReplicated")]
	protected ref array<string> m_aSetSignalNames = {};

	[RplProp(onRplName: "OnSetSignalsReplicated")]
	protected ref array<float> m_aSetSignalValues = {};

	[Attribute(category: "Fixed Wing Simulation", defvalue: "0.1", desc: "Adjustment on actuation velocity when applying trim")]
	float m_fTrimVelocityAdjustment;
	
	[Attribute(category: "Fixed Wing Simulation", defvalue: "0.01")]
	float m_fThrustVelocity;
	
	[Attribute(category: "Fixed Wing Simulation", desc: "Return steering to zero when no input applied.", defvalue: "1")]
	bool m_bAutoZeroSteerAngle;
	
	[Attribute(category: "Fixed Wing Simulation", desc: "Max angle defined in vehicle wheeled simulation steering component. THIS MUST MATCH FOR STEERING STRENGTH TO BE MAPPED CORRECTLY!")]
	float m_fMaxSteerAngle;
	
	[Attribute(category: "Fixed Wing Simulation", defvalue: "8", desc: "Smallest nose wheel angle limit at speed, degrees: above m_fSteerSlowSpeedKmh the limit falls as 1 / speed squared (the same sideways grip at any speed) down to this. 0 or less turns the speed limit off.")]
	float m_fSteerFastAngle;

	[Attribute(category: "Fixed Wing Simulation", defvalue: "-1", desc: "The same smallest limit at speed for the autopilot's steering (holding the centreline on a landing roll), degrees. Below 0: m_fSteerFastAngle. A keyboard player's keys may need a lower one than the autopilot.")]
	float m_fSteerFastAngleAutopilot;
	
	[Attribute(category: "Fixed Wing Simulation", defvalue: "30", desc: "Ground speed up to which the full m_fMaxSteerAngle is allowed [km/h]")]
	float m_fSteerSlowSpeedKmh;
	
	[Attribute(category: "Fixed Wing Simulation", uiwidget: UIWidgets.Auto, params: "100 100 0 0", desc: "Steering speed when actively steering away from center [km/h deg/s]")]
	ref Curve m_fSteeringForwardStrength;
	
	[Attribute(category: "Fixed Wing Simulation", uiwidget: UIWidgets.Auto, params: "100 100 0 0", desc: "Steering speed when actively steering away toward center [km/h deg/s]")]
	ref Curve m_fSteeringBackwardStrength;
	
	[Attribute(category: "Fixed Wing Simulation", uiwidget: UIWidgets.Auto, params: "100 100 0 0", desc: "Steering speed when no steering applied [km/h deg/s]")]
	ref Curve m_fSteeringCenterStrength;
	
	[Attribute(category: "Fixed Wing Simulation", defvalue: "30", desc: "degrees")]
	protected float m_fMinZoomFOV;

	[Attribute(desc: "Names (CompartmentUniqueName) of the seats besides the pilots' whose occupants are crew: they may use the jump light, the cargo controls and other crew controls. Empty: everyone in a seat may.", category: "Crew")]
	protected ref array<string> m_aCrewSeats;

	[Attribute("0 0 0", UIWidgets.Coords, "One corner of the space people can stand in inside the aircraft (model space, feet). Someone standing there may use crew controls. Both corners 0: nobody stands inside", category: "Crew")]
	protected vector m_vCabinMin;

	[Attribute("0 0 0", UIWidgets.Coords, "The opposite corner", category: "Crew")]
	protected vector m_vCabinMax;

	protected ref R3D_CallLimit m_ActionLimit = new R3D_CallLimit(10, 20);	// server: switches thrown on this aircraft
	protected ref R3D_CallLimit m_GearLimit = new R3D_CallLimit(4, 8);		// server: gear lever calls from the pilot's machine
	
	protected ref array<ADM_EngineComponent> m_Engines = {};
	protected ADM_FixedWingSimulation m_FixedWingSim;
	protected ADM_AirplaneInput m_AirplaneInput;
	protected RplComponent m_RplComponent;
	protected CameraManager m_CameraManager;
	protected float m_fFOVMax;
	
	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		array<Managed> components = {};
		owner.FindComponents(ADM_EngineComponent, components);
		foreach (Managed cmp : components)
		{
			ADM_EngineComponent engCmp = ADM_EngineComponent.Cast(cmp);
			if (engCmp) m_Engines.Insert(engCmp);
		}
		
		m_FixedWingSim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		m_AirplaneInput = ADM_AirplaneInput.Cast(owner.FindComponent(ADM_AirplaneInput));
		m_RplComponent = RplComponent.Cast(owner.FindComponent(RplComponent));
		m_CameraManager = GetGame().GetCameraManager();

		// The damage manager reference the vanilla VehicleControllerComponent.OnPostInit sets, without calling it (its event
		// handlers would also hand empty aircraft to the garbage system). Vanilla's ValidateCanMove, called from the vehicle
		// damage manager's collision handling, reads it unchecked, so every hard collision threw a null pointer.
		m_DamageManager = SCR_VehicleDamageManagerComponent.Cast(owner.FindComponent(SCR_VehicleDamageManagerComponent));
		
		if (m_CameraManager)
			m_fFOVMax = m_CameraManager.GetVehicleFOV();
		else
			m_fFOVMax = 75;
	}
	
	//------------------------------------------------------------------------------------------------
	ADM_FixedWingSimulation GetFixedWingSimulation()
	{
		return m_FixedWingSim;
	}
	
	//------------------------------------------------------------------------------------------------
	ADM_AirplaneInput GetAirplaneInput()
	{
		return m_AirplaneInput;
	}
	
	//------------------------------------------------------------------------------------------------
	//! The seat is one of the crew's (R3D_CrewAccess)
	bool IsCrewSeat(BaseCompartmentSlot seat)
	{
		if (!seat)
			return false;
		return !m_aCrewSeats || m_aCrewSeats.IsEmpty() || m_aCrewSeats.Contains(seat.GetCompartmentUniqueName());
	}

	//------------------------------------------------------------------------------------------------
	//! The space people can stand in is set up
	bool HasCabin()
	{
		return vector.DistanceSq(m_vCabinMin, m_vCabinMax) >= 0.01;
	}

	//! Standing inside the aircraft (R3D_CrewAccess)
	bool IsInCabin(IEntity user)
	{
		if (!user || !HasCabin())
			return false;
		vector at = GetOwner().CoordToLocal(user.GetOrigin());
		for (int i = 0; i < 3; i++)
		{
			if (at[i] < Math.Min(m_vCabinMin[i], m_vCabinMax[i]) || at[i] > Math.Max(m_vCabinMin[i], m_vCabinMax[i]))
				return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: one more switch may be thrown on this aircraft now. Every action asks this before it does anything.
	bool TakeAction()
	{
		return Replication.IsServer() && m_ActionLimit.TakeNow();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: the power the running engines must at least have given (0..1) over the last POWER_WINDOW for the way the
	//! aircraft moved, when another machine flies it and only tells its throttle. Low on purpose: level flight of a very
	//! good glider. At the end of each window every running engine is charged what its throttle did not account for.
	float GetLeastPower()
	{
		if (!m_RplComponent || m_RplComponent.IsProxy() || m_RplComponent.IsOwner())
		{
			m_fPowerAt = 0;
			return 0;
		}
		float now = GetOwner().GetWorld().GetWorldTime() * 0.001;
		if (now - m_fPowerAt < POWER_WINDOW && now >= m_fPowerAt)
			return m_fLeastPower;
		Physics ph = GetOwner().GetPhysics();
		if (!ph)
			return 0;
		float v = ph.GetVelocity().Length();
		float energy = 0.5 * v * v + 9.81 * GetOwner().GetOrigin()[1];	// J/kg
		float time = now - m_fPowerAt;
		float share;
		if (m_fPowerAt > 0 && time < POWER_WINDOW * 2 && v > 40 && GetOwner().GetOrigin()[1] - GetOwner().GetWorld().GetSurfaceY(GetOwner().GetOrigin()[0], GetOwner().GetOrigin()[2]) > 30)
		{
			float thrust;
			foreach (ADM_EngineComponent engine : m_Engines)
			{
				if (engine.GetEngineStatus())
					thrust += engine.GetMaxThrust();
			}
			// (wind and rising air give some of it: seven tenths)
			float need = ((energy - m_fPowerEnergy) / time / v * 0.7 + 9.81 / BEST_GLIDE) * ph.GetMass();	// N
			if (thrust > 0)
				share = Math.Clamp(need / thrust, 0, 1);
		}
		foreach (ADM_EngineComponent running : m_Engines)
			running.SettlePower(share);
		m_fPowerAt = now;
		m_fPowerEnergy = energy;
		m_fLeastPower = share;
		return share;
	}
	protected static const float POWER_WINDOW = 10;	// s
	protected static const float BEST_GLIDE = 25;	// lift over drag
	protected float m_fPowerAt;
	protected float m_fPowerEnergy;
	protected float m_fLeastPower;

	//------------------------------------------------------------------------------------------------
	array<ADM_EngineComponent> GetEngines()
	{
		return m_Engines;
	}
	
	//------------------------------------------------------------------------------------------------
	//! The aircraft is destroyed (ADM_FixedWingSimulation.OnDestroyed): engines, APU and electrics go off with it, so
	//! their sounds stop (the engine components stop their own RPM). Runs wherever the destruction is seen; the
	//! signals and switches are also replicated from the server.
	void OnAircraftDestroyed()
	{
		m_bIsEngineOn = false;
		m_bIsAPUOn = false;
		m_bIsPowerOn = false;
		if (IsEngineOn())
			ForceStopEngine();
		SignalsManagerComponent sigs = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (sigs)
		{
			foreach (string name : {"AircraftIsEngineOn", "AircraftIsAPUOn", "AircraftIsPowerOn", "PropRPM"})
			{
				int idx = sigs.FindSignal(name);
				if (idx != -1)
					sigs.SetSignalValue(idx, 0);
			}
		}
		if (m_RplComponent && m_RplComponent.IsProxy())
			return;
		Replication.BumpMe();
		// the server: wrecks are cleared away in time like those of other vehicles (vanilla does this from the OnPostInit
		// that is not called here); an intact aircraft left empty stays
		SCR_GarbageSystem garbage = SCR_GarbageSystem.GetByEntityWorld(GetOwner());
		if (garbage)
			garbage.Insert(GetOwner());
	}

	//------------------------------------------------------------------------------------------------
	bool IsAirplaneEngineOn()
	{
		return m_bIsEngineOn;
	}
	
	//------------------------------------------------------------------------------------------------
	bool GetAPUStatus()
	{
		return m_bIsAPUOn;
	}
	
	//------------------------------------------------------------------------------------------------
	bool GetPowerStatus()
	{
		return m_bIsPowerOn;
	}
	
	//------------------------------------------------------------------------------------------------
	bool IsGearDeployed()
	{
		return m_bGearDeployed;
	}
	
	//------------------------------------------------------------------------------------------------
	void ResetTrim()
	{
		m_FixedWingSim.ResetTrim();
	}
	
	//------------------------------------------------------------------------------------------------
	void UpdateFOV(float fovZoom)
	{
		float fov = m_fFOVMax + (m_fMinZoomFOV-m_fFOVMax)*fovZoom;
		m_CameraManager.SetVehicleFOV(fov);
	}
	
	//------------------------------------------------------------------------------------------------
	//! Server only: called by the cockpit actions, which check whether it is allowed. Not a remote call.
	void Rpc_Server_ToggleEngine(int idx)
	{
		if (!Replication.IsServer())
			return;
		foreach(ADM_EngineComponent engine : m_Engines)
		{
			if (idx < 0 || engine.GetIndex() == idx)
				engine.SetEngineStatus(!engine.GetEngineStatus());
		}

		m_bIsEngineOn = false;
		foreach (ADM_EngineComponent eng : m_Engines)
		{
			m_bIsEngineOn |= eng.GetEngineStatus();
		}

		// The vanilla wheeled simulation holds full wheel brake while its own engine is off,
		// which pins the aircraft in place. Keep it running whenever the aircraft engines are.
		if (m_bIsEngineOn && !IsEngineOn())
			ForceStartEngine();
		else if (!m_bIsEngineOn && IsEngineOn())
			ForceStopEngine();
		auto sigs = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		int sig_idx = sigs.AddOrFindMPSignal("AircraftIsEngineOn", 0, 30, 0, SignalCompressionFunc.Bool);
		sigs.SetSignalValue(sig_idx, m_bIsEngineOn);
		Replication.BumpMe();
	}
	
	//------------------------------------------------------------------------------------------------
	//! Server only: called by the cockpit actions, which check whether it is allowed. Not a remote call.
	void Rpc_Server_ToggleAPU()
	{
		if (!Replication.IsServer())
			return;
		m_bIsAPUOn = !m_bIsAPUOn;
		auto sigs = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		int sig_idx = sigs.AddOrFindMPSignal("AircraftIsAPUOn", 0, 30, 0, SignalCompressionFunc.Bool);
		sigs.SetSignalValue(sig_idx, m_bIsAPUOn);
		Replication.BumpMe();
	}
	
	//------------------------------------------------------------------------------------------------
	//! Server only: called by the cockpit actions, which check whether it is allowed. Not a remote call.
	void Rpc_Server_TogglePower()
	{
		if (!Replication.IsServer())
			return;
		m_bIsPowerOn = !m_bIsPowerOn;
		auto sigs = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		int sig_idx = sigs.AddOrFindMPSignal("AircraftIsPowerOn", 0, 30, 0, SignalCompressionFunc.Bool);
		sigs.SetSignalValue(sig_idx, m_bIsPowerOn);
		Replication.BumpMe();
	}
	
	//------------------------------------------------------------------------------------------------
	//! Server only: called by the cockpit actions and the ramp, which check whether it is allowed. Not a remote call: as one
	//! it let the owner's machine set any signal, and add names to the replicated lists without end.
	void Rpc_Server_SetSignalValue(string name, float value)
	{
		if (!Replication.IsServer() || !R3D_OwnerMoveCheck.IsUsableNumber(value))
			return;
		if (!m_aSetSignalNames.Contains(name) && m_aSetSignalNames.Count() >= MAX_SET_SIGNALS)
		{
			Print("ADM_AirplaneControllerComponent: more than " + MAX_SET_SIGNALS + " signals set by actions, left out: " + name, LogLevel.ERROR);
			return;
		}
		auto sigs = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (!sigs)
			return;
		int sig_idx = sigs.AddOrFindMPSignal(name, 0, 30, 0, SignalCompressionFunc.None);
		if (sig_idx < 0)
			sig_idx = sigs.FindSignal(name);	// a local signal of that name exists (bound by the anim graph)
		if (sig_idx >= 0)
			sigs.SetSignalValue(sig_idx, value);
		int i = m_aSetSignalNames.Find(name);
		if (i < 0)
		{
			m_aSetSignalNames.Insert(name);
			m_aSetSignalValues.Insert(value);
		}
		else
		{
			m_aSetSignalValues[i] = value;
		}
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! The value last set through Rpc_Server_SetSignalValue, the same on every machine; otherwise when it was never set.
	//! Decide the next position of a switch from this, not from the signal: while a player flies the aircraft, the game puts
	//! the server's own copy of a signal back to 0, so a server that reads it repeats the first step for ever.
	float GetSetSignal(string name, float otherwise)
	{
		int i = m_aSetSignalNames.Find(name);
		if (i < 0 || i >= m_aSetSignalValues.Count())
			return otherwise;
		return m_aSetSignalValues[i];
	}

	//! Something has set this signal through Rpc_Server_SetSignalValue
	bool IsSignalSet(string name)
	{
		return m_aSetSignalNames.Contains(name);
	}

	//------------------------------------------------------------------------------------------------
	//! Proxies (and players joining later): apply the replicated signal values to this machine's signals
	protected void OnSetSignalsReplicated()
	{
		auto sigs = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (!sigs)
			return;
		int n = Math.Min(m_aSetSignalNames.Count(), m_aSetSignalValues.Count());
		for (int i = 0; i < n; i++)
		{
			int idx = sigs.FindSignal(m_aSetSignalNames[i]);
			if (idx < 0)
				idx = sigs.AddOrFindSignal(m_aSetSignalNames[i]);
			sigs.SetSignalValue(idx, m_aSetSignalValues[i]);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	//! Authority: power, APU and every engine running at this throttle, gear up: an aircraft that starts in the air
	//! Authority: switches the power and every engine on the way a pilot does, so they spool up to idle over their
	//! m_fSpinUpTime with the start-up sound (HotStart puts them at running speed at once, for aircraft spawned flying)
	void StartEngines()
	{
		if (m_RplComponent && m_RplComponent.IsProxy())
			return;
		SignalsManagerComponent sigs = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (!m_bIsPowerOn)
		{
			m_bIsPowerOn = true;
			if (sigs)
				sigs.SetSignalValue(sigs.AddOrFindMPSignal("AircraftIsPowerOn", 0, 30, 0, SignalCompressionFunc.Bool), true);
		}
		m_bIsEngineOn = false;
		foreach (ADM_EngineComponent engine : m_Engines)
		{
			if (!engine.GetEngineStatus())
				engine.SetEngineStatus(true);	// refuses a failed or dry engine
			m_bIsEngineOn |= engine.GetEngineStatus();
		}
		if (m_bIsEngineOn && !IsEngineOn())
			ForceStartEngine();
		if (sigs)
			sigs.SetSignalValue(sigs.AddOrFindMPSignal("AircraftIsEngineOn", 0, 30, 0, SignalCompressionFunc.Bool), m_bIsEngineOn);
		Replication.BumpMe();
	}

	//! Authority: every engine switched off, the way a pilot does it once parked (the power stays on, for the ramp)
	void StopEngines()
	{
		if (m_RplComponent && m_RplComponent.IsProxy())
			return;
		foreach (ADM_EngineComponent engine : m_Engines)
		{
			if (engine.GetEngineStatus())
				engine.SetEngineStatus(false);
		}
		m_bIsEngineOn = false;
		if (IsEngineOn())
			ForceStopEngine();
		SignalsManagerComponent sigs = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (sigs)
			sigs.SetSignalValue(sigs.AddOrFindMPSignal("AircraftIsEngineOn", 0, 30, 0, SignalCompressionFunc.Bool), false);
		Replication.BumpMe();
	}

	//! Authority: an engine stopped by itself (out of fuel, failed). The aircraft's own "engines on" flag and signal follow
	//! the engines, so the start action works again after refuelling. The vanilla wheeled engine is left running: with it
	//! off the wheels are held on full brake, which is not wanted on an aircraft still rolling or flying.
	void OnEngineStoppedByItself()
	{
		if (m_RplComponent && m_RplComponent.IsProxy())
			return;
		bool any = IsAnyEngineOn();
		if (any == m_bIsEngineOn)
			return;
		m_bIsEngineOn = any;
		SignalsManagerComponent sigs = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (sigs)
			sigs.SetSignalValue(sigs.AddOrFindMPSignal("AircraftIsEngineOn", 0, 30, 0, SignalCompressionFunc.Bool), m_bIsEngineOn);
		Replication.BumpMe();
	}

	//! True when at least one engine is switched on (running or spooling up). The controller's own engine flag can
	//! still say "on" after every engine has stopped by itself (out of fuel, failed).
	bool IsAnyEngineOn()
	{
		foreach (ADM_EngineComponent engine : m_Engines)
		{
			if (engine.GetEngineStatus())
				return true;
		}
		return false;
	}

	//! True when every engine that is switched on has spooled up to idle (and at least one is on)
	bool AreEnginesAtIdle()
	{
		bool any;
		foreach (ADM_EngineComponent engine : m_Engines)
		{
			if (!engine.GetEngineStatus())
				continue;
			if (!engine.IsAtIdle())
				return false;
			any = true;
		}
		return any;
	}

	void HotStart(float throttle, bool gearUp = true)
	{
		if (m_RplComponent && m_RplComponent.IsProxy())
			return;
		m_bIsEngineOn = false;
		foreach (ADM_EngineComponent engine : m_Engines)
		{
			engine.HotStart(throttle);
			m_bIsEngineOn |= engine.GetEngineStatus();
		}
		m_bIsPowerOn = true;
		if (m_bIsEngineOn && !IsEngineOn())
			ForceStartEngine();
		SignalsManagerComponent sigs = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (sigs)
		{
			sigs.SetSignalValue(sigs.AddOrFindMPSignal("AircraftIsEngineOn", 0, 30, 0, SignalCompressionFunc.Bool), m_bIsEngineOn);
			sigs.SetSignalValue(sigs.AddOrFindMPSignal("AircraftIsPowerOn", 0, 30, 0, SignalCompressionFunc.Bool), true);
		}
		if (gearUp == m_bGearDeployed)
			Rpc_Server_ToggleGear();
		if (m_AirplaneInput)
		{
			m_AirplaneInput.SetPilotThrust(throttle);
			m_AirplaneInput.SetPilotBrakes(0, false);
		}
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	void ToggleGear()
	{
		if (Replication.IsServer())
			Rpc_Server_ToggleGear();
		else
			Rpc(RpcAsk_ToggleGear);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ToggleGear()
	{
		// from the machine flying it: its player, awake in a pilot seat, or its autopilot
		if (!m_GearLimit.TakeNow())
			return;
		R3D_AutopilotComponent ap = R3D_AutopilotComponent.Cast(GetOwner().FindComponent(R3D_AutopilotComponent));
		Vehicle vehicle = Vehicle.Cast(GetOwner());
		if ((ap && ap.IsEngaged()) || (vehicle && R3D_CrewAccess.IsFit(vehicle.GetPilot())))
			Rpc_Server_ToggleGear();
	}

	//------------------------------------------------------------------------------------------------
	//! Server only: called by the cockpit action and the autopilot, which check whether it is allowed. Not a remote call.
	void Rpc_Server_ToggleGear()
	{
		if (!Replication.IsServer())
			return;
		m_bGearDeployed = !m_bGearDeployed;
		
		for (int i=0; i < m_FixedWingSim.m_bGearDeployed.Count(); i++)
		{
			m_FixedWingSim.m_bGearDeployed[i] = m_bGearDeployed;
		}
		m_FixedWingSim.SendGearCommand();
		Replication.BumpMe();
	}
}