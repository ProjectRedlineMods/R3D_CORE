//! Which way a propeller turns, seen from behind the aircraft
enum R3D_EPropRotation
{
	NONE = 0,
	CLOCKWISE = 1,
	COUNTER_CLOCKWISE = -1
}

[EntityEditorProps(category: "GameScripted/Aerodynamics", description: "")]
class ADM_EngineComponentClass: R3D_AircraftFrameComponentClass
{
}

//! A brief explanation of what this component does.
//! The explanation can be spread across multiple lines.
//! This should help with quickly understanding the script's purpose.
class ADM_EngineComponent : R3D_AircraftFrameComponent
{
	[Attribute()]
	protected int m_EngIndex;
	
	[Attribute()]
	protected ref PointInfo m_vThrustInfo;
	
	[Attribute()]
	protected float m_fMaxThrust;
	
	[Attribute("0", UIWidgets.EditBox, "Propeller shaft power, kW: the pull falls off with airspeed as efficiency x power / speed once that is below m_fMaxThrust (the static pull). 0: the same pull at any speed")]
	protected float m_fShaftPower;
	
	[Attribute("0.8", UIWidgets.EditBox, "Propeller efficiency at speed, 0..1 (with m_fShaftPower)")]
	protected float m_fPropEfficiency;
	
	[Attribute("0", UIWidgets.EditBox, "Propeller diameter, m: its slipstream raises the airflow over the wing sections behind it (ADM_WingSection m_iSlipstreamEngine). 0: no slipstream")]
	protected float m_fPropDiameter;
	
	[Attribute("0", UIWidgets.EditBox, "Jet thrust lost per Mach of airspeed along the thrust line: thrust x max(0.05, 1 - lapse x Mach). About 0.6 for a high-bypass turbofan, 0.2 for a low-bypass one, 0: the same thrust at any speed")]
	protected float m_fThrustMachLapse;
	
	[Attribute("0", UIWidgets.EditBox, "Thrust (or shaft power) scales with (air density / sea-level density) ^ this. About 0.7 for jets, 1 for piston and turboprop power, 0: no change with altitude")]
	protected float m_fThrustDensityExp;
	
	[Attribute("0", UIWidgets.EditBox, "Drag coefficient of the propeller disc at flight idle (with m_fPropDiameter): a running propeller at idle pitch holds the aircraft back by this x dynamic pressure x disc area, fading out as the power comes up. About 0.1 for a turboprop, 0: none")]
	protected float m_fPropIdleDrag;

	[Attribute("0", UIWidgets.CheckBox, "Propeller pull also limited by the ideal disc (momentum theory, with m_fShaftPower and m_fPropDiameter): the power must also speed up the air through the disc, so near the static pull and at low speed the pull is less than efficiency x power / speed. Off: only that limit (the old behaviour)")]
	protected bool m_bPropDiscLimit;

	[Attribute("0.85", UIWidgets.EditBox, "With m_bPropDiscLimit: share of the shaft power the blades turn into ideal disc work (blade drag and swirl lost), 0..1. The disc loss itself comes from momentum theory, so this is above m_fPropEfficiency")]
	protected float m_fPropProfileEfficiency;

	[Attribute("0", UIWidgets.ComboBox, "Which way the propeller turns, seen from behind. Set, the propeller turns the aircraft too: torque roll, uneven blade pull with the nose up, and swirl on the fin (ADM_WingSection m_fSwirlShare). Needs m_fShaftPower, m_fPropDiameter and m_fMaxRPM (the propeller's own speed). NONE: no turning effects", "", ParamEnumArray.FromEnum(R3D_EPropRotation), category: "Propeller turning effects")]
	protected R3D_EPropRotation m_ePropRotation;

	[Attribute("1", UIWidgets.EditBox, "Share of the propeller's torque that rolls the aircraft the other way, 0..1. A wing behind the propeller straightens part of the swirl and so gives some of it back; 1: nothing given back", category: "Propeller turning effects")]
	protected float m_fPropTorqueShare;

	[Attribute("0", UIWidgets.EditBox, "Propeller solidity: blade area over disc area (blades x mean chord / (pi x radius)), 0.15 to 0.3 for a turboprop. The part of the uneven blade pull that does not depend on power. 0: only the part that grows with the pull", category: "Propeller turning effects")]
	protected float m_fPropSolidity;
	protected ADM_FixedWingSimulation m_FixedWingSim;
	
	// Minimum throttle before engine cannot sustain operation (e.g combustion engines)
	[Attribute(defvalue: "0", params: "0 1", uiwidget: UIWidgets.Slider)]
	protected float m_fMinThrottle;
	
	// Maximum throttle before engine cannot sustain operation (afterburner)
	[Attribute(defvalue: "1", params: "1 2", uiwidget: UIWidgets.Slider)]
	protected float m_fMaxThrottle;
	
	[Attribute()]
	protected string m_sHitzone;
	
	private vector m_vNozzleExit, m_vExhaustDirection;
	private float m_fThrottle = 0.0;
	private float m_fPower = 0.0;	// spooled throttle: what RPM, blade pitch and thrust all follow
	private SignalsManagerComponent m_SignalManager = null;
	private ADM_AirplaneInput m_input = null;
	private RplComponent m_RplComponent = null;
	private SCR_VehicleDamageManagerComponent m_DamageManager = null;
	private HitZone m_HitZone;
	
	private float m_fRotation = 0;
	private float m_fRPM;
	
	[RplProp()]
	private bool m_bIsEngineOn;

	[RplProp()]
	protected bool m_bUpToSpeed;	// the authority's engine has reached idle: see EOnFrame
	
	[Attribute()]
	protected float m_fMinRPM;
	
	[Attribute()]
	protected float m_fMaxRPM;
	
	// Seconds to spool from stopped to m_fMinRPM after the engine starts (0 = instant)
	[Attribute(defvalue: "0", params: "0 120 0.5", uiwidget: UIWidgets.Slider)]
	protected float m_fSpinUpTime;
	
	// Seconds to wind down from m_fMinRPM to stopped after the engine shuts off (0 = instant)
	[Attribute(defvalue: "0", params: "0 120 0.5", uiwidget: UIWidgets.Slider)]
	protected float m_fSpinDownTime;
	
	// Seconds for the engine power to follow a full throttle change (0 = instant). RPM, blade pitch, thrust and the
	// engine sound all follow this one spooled power, so they stay in step. Power holds at idle until the engine is spooled up.
	[Attribute(defvalue: "0", params: "0 60 0.5", uiwidget: UIWidgets.Slider)]
	protected float m_fThrottleResponseTime;
	
	[Attribute("1", UIWidgets.EditBox, "How a turbine follows the throttle: the speed of the power change at idle as a share of that at full power (with m_fThrottleResponseTime, which stays the time from idle to full). Below 1 it picks up slowly from idle and quicker higher up, and drops fast first on the way down. 1: the same speed throughout", "0.05 1 0.05")]
	protected float m_fSpoolIdleShare;
	
	// Largest turn of the rotation signal per frame in degrees, so propeller blades don't strobe at high RPM (0 = no limit).
	// Keep it below half the blade spacing, e.g. 25 for six blades.
	[Attribute(defvalue: "0", params: "0 180 1", uiwidget: UIWidgets.Slider)]
	protected float m_fMaxRotationPerFrame;
	
	// Propeller blade angle in degrees when the engine is off (feathered). 0 = no PropPitch signal.
	// Published as signal PropPitch<index> for the anim graph to turn the blade bones.
	[Attribute(defvalue: "0", params: "0 120 0.5", uiwidget: UIWidgets.Slider, category: "Propeller pitch")]
	protected float m_fFeatherPitch;

	// Blade angle in degrees with the engine running at zero throttle
	[Attribute(defvalue: "0", params: "-30 120 0.5", uiwidget: UIWidgets.Slider, category: "Propeller pitch")]
	protected float m_fIdlePitch;

	// Blade angle in degrees at full throttle
	[Attribute(defvalue: "0", params: "-30 120 0.5", uiwidget: UIWidgets.Slider, category: "Propeller pitch")]
	protected float m_fMaxPitch;

	// How fast the blades turn to a new angle, degrees per second (0 = instant)
	[Attribute(defvalue: "15", params: "0 180 0.5", uiwidget: UIWidgets.Slider, category: "Propeller pitch")]
	protected float m_fPitchRate;

	// Reverse: throttle input below 0 (on the ground only, see ADM_AirplaneInput) runs from idle through ground idle
	// (beta, no thrust) to full reverse at -1. Thrust at full reverse as a fraction of m_fMaxThrust; 0 = no reverse
	[Attribute(defvalue: "0", params: "0 1 0.05", uiwidget: UIWidgets.Slider, category: "Reverse")]
	protected float m_fReverseThrust;

	// Throttle input at ground idle: above it (up to 0) the blades only flatten, below it reverse thrust builds
	[Attribute(defvalue: "-0.5", params: "-1 0 0.01", uiwidget: UIWidgets.Slider, category: "Reverse")]
	protected float m_fGroundIdleInput;

	// Blade angle in degrees at full reverse
	[Attribute(defvalue: "-10", params: "-30 30 0.5", uiwidget: UIWidgets.Slider, category: "Reverse")]
	protected float m_fReversePitch;

	// Damage (0..1 of the m_sHitzone hit zone's health lost) at which the engine fails: it shuts down and cannot be
	// started again until repaired. Effects key off GetDamage too (thick exhaust smoke from 0.5, bent propeller once failed).
	[Attribute(defvalue: "0.75", params: "0.05 1 0.05", uiwidget: UIWidgets.Slider, category: "Damage")]
	protected float m_fFailDamage;

	// Seconds a failed engine takes to stop from where it was (it seizes and the bent propeller stops almost at once)
	[Attribute(defvalue: "1.5", params: "0 120 0.1", uiwidget: UIWidgets.Slider, category: "Damage")]
	protected float m_fFailSpinDownTime;

	// Fuel burned at idle power, litres per hour (times the game's global fuel consumption scale, as for vanilla
	// vehicles). 0 with m_fFuelBurnMax 0 = this engine uses no fuel. Drawn evenly from every tank of the vehicle's
	// FuelManagerComponent that still has fuel; the engine flames out when they are all dry and will not start without fuel.
	[Attribute(defvalue: "0", params: "0 5000 1", uiwidget: UIWidgets.Slider, category: "Fuel")]
	protected float m_fFuelBurnIdle;

	// Fuel burned at full power (and full reverse), litres per hour
	[Attribute(defvalue: "0", params: "0 20000 1", uiwidget: UIWidgets.Slider, category: "Fuel")]
	protected float m_fFuelBurnMax;

	protected FuelManagerComponent m_FuelManager;
	protected ref array<BaseFuelNode> m_aFuelNodes = {};

	protected float m_fPitch;
	protected int m_iPitchSignal = -1;

	protected int m_iRotationSignal;
	protected int m_iEngineOnSignal;
	protected bool m_bFirstFrameDone;
	[RplProp(onRplName: "OnHotStarted")]
	protected int m_iHotStarts;	// counts HotStart: the other machines then take the running speed over too
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		
		SetEventMask(owner, EntityEvent.FRAME | EntityEvent.SIMULATE);
		owner.SetFlags(EntityFlags.ACTIVE, true);
		
		if (m_vThrustInfo)
		{
			m_vThrustInfo.Init(owner);
			
			vector thrustMat[4];
			m_vThrustInfo.GetModelTransform(thrustMat);
			m_vNozzleExit = thrustMat[3];
			m_vExhaustDirection = thrustMat[2];
		}
		
		m_input = ADM_AirplaneInput.Cast(GetOwner().FindComponent(ADM_AirplaneInput));
		m_SignalManager = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		m_RplComponent = RplComponent.Cast(owner.FindComponent(RplComponent));
		m_DamageManager = SCR_VehicleDamageManagerComponent.Cast(owner.FindComponent(SCR_VehicleDamageManagerComponent));
		m_FuelManager = FuelManagerComponent.Cast(owner.FindComponent(FuelManagerComponent));
		// engines take their fuel in turn, a quarter interval apart (see BurnFuel)
		m_fFuelTimer = Math.Mod(Math.Max(m_EngIndex - 1, 0), 4) * FUEL_INTERVAL / 4;

		if (m_SignalManager) {
			// every machine spins the propeller and sets its blades itself, from the RPM and pitch it works out each frame:
			// as networked signals the server's copy (a spinning angle sent a few times a second) kept pulling them back
			m_iRotationSignal = m_SignalManager.AddOrFindSignal(string.Format("IntakeRotation%1", m_EngIndex));

			if (m_fFeatherPitch > 0)
			{
				m_fPitch = m_fFeatherPitch;
				m_iPitchSignal = m_SignalManager.AddOrFindSignal(string.Format("PropPitch%1", m_EngIndex), m_fPitch);
			}
		}
	}
	
	int GetIndex()
	{
		return m_EngIndex;
	}
	
	//! The pressure the propeller's thrust adds over its disc, Pa (thrust / disc area): the fully grown slipstream's
	//! dynamic pressure is the free stream's plus this (actuator disc). 0 with no propeller diameter, or in reverse
	float GetSlipstreamPressure()
	{
		if (m_fPropDiameter <= 0)
			return 0;
		// the same step pushes with it: worked out once for both, as long as speed and power are the same
		float t = GetThrustNewtons();
		if (t <= 0)
			return 0;
		return t / (Math.PI * 0.25 * m_fPropDiameter * m_fPropDiameter);
	}
	
	//! True when this engine's propeller also turns the aircraft (m_ePropRotation)
	bool HasPropTurn()
	{
		return m_ePropRotation != R3D_EPropRotation.NONE && m_fShaftPower > 0 && m_fPropDiameter > 0 && m_fMaxRPM > 0;
	}

	//! How the propeller turns the aircraft now, N m: rollRight, pitchUp and yawRight (negative: the other way), and the
	//! speed of the swirl it leaves in its slipstream, m/s, positive to the right above the propeller's axis.
	//! flowLocal: the aircraft's velocity through the air in its own axes, m/s; density: kg/m^3.
	//! - Torque: shaft power / shaft speed, also in reverse, where the engine still drives the propeller the same way.
	//! - Uneven blade pull: with air coming at the disc from the side, the blade that moves against it pulls harder. Blade
	//!   element theory, small angles: moment per m/s across the disc = pull / shaft speed + density x lift slope x
	//!   solidity x pi x radius^3 x airspeed / 8, less at speed, where the air meets the blades at a steep angle. The
	//!   nose goes left with a clockwise propeller and the nose up. Comes in with the shaft speed, gone at feather.
	//! - Swirl: the torque over the air mass flow through the disc and 0.7 of the radius. None in reverse.
	void GetPropTurn(vector flowLocal, float density, out float rollRight, out float pitchUp, out float yawRight, out float swirl)
	{
		rollRight = 0;
		pitchUp = 0;
		yawRight = 0;
		swirl = 0;
		if (!HasPropTurn() || density <= 0 || m_fRPM < m_fMaxRPM * 0.2)
			return;
		float omega = m_fRPM * 2 * Math.PI / 60;	// rad/s
		float radius = m_fPropDiameter * 0.5;
		float pull = GetThrustNewtons();	// (less than 0: reverse, or the drag of an idling propeller)
		if (density != m_fTurnDensity)
		{
			m_fTurnDensity = density;
			m_fTurnLapse = 1;
			if (m_fThrustDensityExp > 0)
				m_fTurnLapse = Math.Pow(Math.Max(density / 1.225, 0.01), m_fThrustDensityExp);
		}
		float torque = m_fShaftPower * 1000 * m_fTurnLapse * Math.Min(Math.AbsFloat(GetThrustFraction()), 1) / omega * Math.Clamp(m_fRPM / m_fMaxRPM * 5 - 1, 0, 1);
		int side = m_ePropRotation;
		rollRight = -side * torque * m_fPropTorqueShare;

		float speed = Math.Max(flowLocal[2], 0);
		float disc = density * Math.PI * radius * radius;
		float through = 0.5 * (speed + Math.Sqrt(speed * speed + 2 * Math.Max(pull, 0) / disc));	// the air's speed at the disc
		float advance = through / (omega * radius);
		float uneven = pull / omega + disc * radius * BLADE_LIFT_SLOPE * m_fPropSolidity * speed / 8 / (1 + 0.3 * advance + 0.57 * advance * advance);
		uneven *= Math.Clamp(m_fRPM / m_fMaxRPM * 2 - 1, 0, 1);
		if (HasPitch() && m_fFeatherPitch > m_fMaxPitch)
			uneven *= Math.Clamp((m_fFeatherPitch - m_fPitch) / (m_fFeatherPitch - m_fMaxPitch), 0, 1);
		yawRight = side * uneven * flowLocal[1];
		pitchUp = -side * uneven * flowLocal[0];

		// (comes in over the first tenth of the pull, not all at once as the propeller goes from drag to pull)
		if (pull > 0 && m_fMaxThrust > 0)
			swirl = side * torque / (disc * through * 0.7 * radius) * Math.Min(pull / (m_fMaxThrust * 0.1), 1);
	}
	protected static const float BLADE_LIFT_SLOPE = 5;	// per radian, a blade of finite length
	protected float m_fTurnDensity = -1;
	protected float m_fTurnLapse = 1;

	//! Looks up m_sHitzone (not ready yet at OnPostInit, and EOnInit is not in this component's event mask)
	protected void ResolveHitZone()
	{
		if (m_HitZone || m_bHitZoneMissing || m_sHitzone.IsEmpty() || !m_DamageManager)
			return;
		m_HitZone = m_DamageManager.GetHitZoneByName(m_sHitzone);
		if (!m_HitZone && ++m_iHitZoneTries > 100)
		{
			m_bHitZoneMissing = true;
			Print(string.Format("ADM_EngineComponent %1: no hit zone named %2", m_EngIndex, m_sHitzone), LogLevel.WARNING);
		}
	}
	protected bool m_bHitZoneMissing;
	protected int m_iHitZoneTries;
	
	void Simulate(IEntity owner, float timeSlice)
	{
		Physics physics = owner.GetPhysics();
		if (m_fThrottle > 2 || !physics || !m_bIsEngineOn)
			return;

		float power = GetThrustFraction();
		if (power == 0 && m_fPropIdleDrag <= 0)
			return;

		vector thrust = -owner.VectorToParent(m_vExhaustDirection) * PullAtSpeed(m_fMaxThrust * power);
		if (thrust.LengthSq() > 100)
			physics.ApplyImpulseAt(owner.CoordToParent(m_vNozzleExit), thrust * timeSlice);
	}
	
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		
		ResolveHitZone();

		// a destroyed aircraft's engines stop dead (the wreck has no turning propellers), on every machine, so nothing
		// driven by RPM (propeller sound and blur, exhaust) keeps going; the authority switches the engine off
		if (IsWrecked())
		{
			m_fRPM = 0;
			m_fPower = 0;
			m_fThrottle = 0;
			if (m_bIsEngineOn && (!m_RplComponent || !m_RplComponent.IsProxy()))
			{
				m_bIsEngineOn = false;
				Replication.BumpMe();
			}
			return;
		}

		if (m_input) m_fThrottle = m_input.GetInput(ADM_InputType.Thrust);
		float lowest = m_fMinThrottle;
		if (m_fReverseThrust > 0 && m_fThrottle < 0)
			lowest = -1;
		m_fThrottle = Math.Clamp(m_fThrottle, lowest, m_fMaxThrottle);
		
		// switched off, stopped and its blades feathered: nothing moves until it is started
		if (m_bIsEngineOn || m_fRPM > 0 || m_fPower != 0 || !m_bFirstFrameDone || (m_iPitchSignal != -1 && m_fPitch != m_fFeatherPitch))
			m_fStoppedFor = 0;
		else if (m_fStoppedFor > STOPPED_AFTER && !m_bUpToSpeed)
			return;
		else
			m_fStoppedFor += timeSlice;

		// a machine that first sees the aircraft with this engine already running (streamed in, joined late) starts it
		// at its running speed, the way HotStart does, instead of spooling the propeller up from a standstill
		if (!m_bFirstFrameDone)
		{
			m_bFirstFrameDone = true;
			if (m_bIsEngineOn && m_bUpToSpeed && m_RplComponent && m_RplComponent.IsProxy())
				TakeRunningSpeed();
		}

		// the same when the engine state arrives after the first frame (joining a running game): the authority's engine is
		// already at idle and this one has barely turned. In a normal start both get there together.
		bool isProxy = m_RplComponent && m_RplComponent.IsProxy();
		if (isProxy && m_bUpToSpeed && m_bIsEngineOn && m_fRPM < m_fMinRPM * 0.8)
			TakeRunningSpeed();

		UpdatePower(timeSlice);
		UpdateRPM(timeSlice);
		UpdatePitch(timeSlice);
		if (!isProxy && m_bUpToSpeed != IsAtIdle())
		{
			m_bUpToSpeed = IsAtIdle();
			Replication.BumpMe();
		}
		if (m_fRPM > 0)
		{
			float turn = m_fRPM * 6 * timeSlice; // 1 rpm = 6 deg/s
			if (m_fMaxRotationPerFrame > 0)
				turn = Math.Min(turn, m_fMaxRotationPerFrame);
			
			m_fRotation = Math.Mod(m_fRotation + turn, 360);
			if (m_SignalManager)
				m_SignalManager.SetSignalValue(m_iRotationSignal, m_fRotation);
		}
		
		bool authority = !m_RplComponent || !m_RplComponent.IsProxy();
		bool outOfFuel;
		if (authority)
			outOfFuel = BurnFuel(timeSlice);

		// a failed engine, or one out of fuel, shuts down (on the authority; m_bIsEngineOn replicates) and winds down
		if (m_bIsEngineOn && authority && (IsFailed() || outOfFuel))
		{
			m_bIsEngineOn = false;
			Replication.BumpMe();
			ADM_AirplaneControllerComponent ctrl = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
			if (ctrl)
				ctrl.OnEngineStoppedByItself();
		}
		
		#ifdef WORKBENCH
		DrawDebug(owner);
		#endif
	}
	
	static const float STOPPED_AFTER = 30;	// s, longer than the blades take to feather
	protected float m_fStoppedFor;

	//! Moves m_fPower toward the throttle over m_fThrottleResponseTime. It stays at idle (0) while the engine is off
	//! or still spooling up to m_fMinRPM, so the aircraft cannot pull away before the engine is running.
	protected void UpdatePower(float timeSlice)
	{
		float target = m_fThrottle;
		if (!m_bIsEngineOn || m_fRPM < m_fMinRPM * 0.98)
			target = 0;
		if (m_fThrottleResponseTime <= 0)
		{
			m_fPower = target;
			return;
		}
		// a turbine's power change speeds up with the power it has: from idle share to 1 of the same curve, the whole way
		// in m_fThrottleResponseTime. Worked out exactly, so it is the same at any frame rate (reverse and after a shutdown: the plain way below)
		if (m_bIsEngineOn && m_fSpoolIdleShare > 0 && m_fSpoolIdleShare < 0.99 && m_fPower >= 0 && target >= 0)
		{
			float pos = m_fSpoolIdleShare + (1 - m_fSpoolIdleShare) * m_fPower;
			float growth = Math.Pow(m_fSpoolIdleShare, -timeSlice / m_fThrottleResponseTime);
			if (m_fPower < target)
				m_fPower = Math.Min((pos * growth - m_fSpoolIdleShare) / (1 - m_fSpoolIdleShare), target);
			else
				m_fPower = Math.Max((pos / growth - m_fSpoolIdleShare) / (1 - m_fSpoolIdleShare), target);
			return;
		}
		float step = timeSlice / m_fThrottleResponseTime;
		if (m_fPower < target)
			m_fPower = Math.Min(m_fPower + step, target);
		else
			m_fPower = Math.Max(m_fPower - step, target);
	}

	//! The pull now, newtons (negative in reverse), with the propeller's fall-off with airspeed
	float GetThrustNewtons()
	{
		return PullAtSpeed(m_fMaxThrust * GetThrustFraction());
	}
	
	//! Static thrust at full power, N
	float GetMaxThrust()
	{
		return m_fMaxThrust;
	}

	//! A forward pull limited by the shaft power at the current airspeed along the thrust line: efficiency x power x
	//! the power share / speed (the static pull below the speed where that crosses it). Reverse and no power: as given
	protected float PullAtSpeed(float pull)
	{
		if (m_fMaxThrust <= 0)
			return pull;
		IEntity owner = GetOwner();
		if (!owner || !owner.GetPhysics())
			return pull;
		vector velocity = owner.GetPhysics().GetVelocity();
		float now = owner.GetWorld().GetWorldTime();
		if (pull == m_fPullFor && now == m_fPullAt && velocity == m_vPullVelocity && m_bIsEngineOn == m_bPullOn)
			return m_fPull;
		m_fPullFor = pull;
		m_fPullAt = now;
		m_vPullVelocity = velocity;
		m_bPullOn = m_bIsEngineOn;
		m_fPull = WorkOutPull(pull, owner, velocity);
		return m_fPull;
	}
	protected float m_fPull;			// the last one, and what it was worked out for
	protected float m_fPullFor = -1;
	protected float m_fPullAt = -1;
	protected vector m_vPullVelocity;
	protected bool m_bPullOn;

	protected float WorkOutPull(float pull, IEntity owner, vector velocity)
	{
		bool idleDrag = m_fPropIdleDrag > 0 && m_fPropDiameter > 0 && m_bIsEngineOn;
		if (pull < 0)
			return pull - IdleDiscDrag(1);	// reverse: on top of the idle disc drag, so more reverse never brakes less
		if (pull == 0 && !idleDrag)
			return pull;
		if (m_fShaftPower <= 0 && m_fThrustMachLapse <= 0 && m_fThrustDensityExp <= 0 && !idleDrag)
			return pull;
		// airspeed along the thrust line (the wind the wing sees too)
		vector air = velocity;
		if (!m_FixedWingSim)
			m_FixedWingSim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		float altitude = 0;
		if (m_FixedWingSim)
		{
			air = air + m_FixedWingSim.GetWindVector();
			altitude = m_FixedWingSim.GetAltitude();
		}
		float v = vector.Dot(air, -owner.VectorToParent(m_vExhaustDirection));
		float lapse = 1;
		if (m_fThrustDensityExp > 0)
		{
			float sigma = ADM_InternationalStandardAtmosphere.GetValue(altitude, ADM_ISAProperties.Density) / 1.225;
			lapse = Math.Pow(Math.Max(sigma, 0.01), m_fThrustDensityExp);
		}
		if (m_fThrustMachLapse > 0 && v > 0)
		{
			float mach = v / ADM_InternationalStandardAtmosphere.GetValue(altitude, ADM_ISAProperties.SpeedOfSound);
			lapse *= Math.Max(0.05, 1 - m_fThrustMachLapse * mach);
		}
		float share = pull / m_fMaxThrust;
		float result = pull * lapse;
		if (m_fShaftPower > 0 && v > 1)
			result = Math.Min(result, m_fPropEfficiency * m_fShaftPower * 1000 * lapse * share / v);
		if (m_bPropDiscLimit && m_fShaftPower > 0 && m_fPropDiameter > 0 && result > 0)
		{
			float rho = ADM_InternationalStandardAtmosphere.GetValue(altitude, ADM_ISAProperties.Density);
			result = Math.Min(result, DiscPull(m_fPropProfileEfficiency * m_fShaftPower * 1000 * lapse * share, Math.Max(v, 0), rho * Math.PI * 0.25 * m_fPropDiameter * m_fPropDiameter, result));
		}
		// a running propeller near idle pitch: disc drag, fading out by a quarter of the power
		if (idleDrag)
			result -= IdleDiscDrag(Math.Clamp(1 - share * 4, 0, 1));
		return result;
	}
	
	//! The most an ideal propeller disc pulls with this power, newtons: momentum theory, power = pull x (v + w), with
	//! the speed added at the disc w = (sqrt(v^2 + 2 pull / (rho A)) - v) / 2. Solved by iteration from the guess;
	//! rhoA = air density x disc area. Static (v 0): (2 rho A power^2)^(1/3)
	static float DiscPull(float power, float v, float rhoA, float guess)
	{
		if (power <= 0 || rhoA <= 0)
			return 0;
		// (from at most the static pull, the most this power gives at any speed: the iteration then closes in fast)
		float t = Math.Clamp(guess, 1, Math.Pow(2 * rhoA * power * power, 1.0 / 3.0));
		for (int i = 0; i < 14; i++)
			t = 0.5 * t + power / (v + Math.Sqrt(v * v + 2 * t / rhoA));	// damped: t = 2 P / (v + sqrt(..)), averaged
		return t;
	}

	//! Drag of the propeller disc at idle pitch, newtons, times the given share: dynamic pressure along the thrust line x
	//! disc area x m_fPropIdleDrag, scaled by how far the propeller is spun up (none while stopped, starting or off)
	protected float IdleDiscDrag(float share)
	{
		if (share <= 0 || m_fPropIdleDrag <= 0 || m_fPropDiameter <= 0 || !m_bIsEngineOn || m_fMaxRPM <= 0)
			return 0;
		IEntity owner = GetOwner();
		if (!owner || !owner.GetPhysics())
			return 0;
		vector air = owner.GetPhysics().GetVelocity();
		float altitude = 0;
		if (!m_FixedWingSim)
			m_FixedWingSim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		if (m_FixedWingSim)
		{
			air = air + m_FixedWingSim.GetWindVector();
			altitude = m_FixedWingSim.GetAltitude();
		}
		float v = vector.Dot(air, -owner.VectorToParent(m_vExhaustDirection));
		if (v <= 1)
			return 0;
		float rho = ADM_InternationalStandardAtmosphere.GetValue(altitude, ADM_ISAProperties.Density);
		float disc = Math.PI * 0.25 * m_fPropDiameter * m_fPropDiameter;
		float spun = Math.Clamp(m_fRPM / m_fMaxRPM, 0, 1);
		return 0.5 * rho * v * v * disc * m_fPropIdleDrag * share * spun;
	}
	
	//! Thrust as a fraction of m_fMaxThrust, negative in reverse. A propeller with pitch set up pulls by its actual
	//! blade angle and speed, the same state GetPropLoad (and so the sound) reads; other engines by the spooled power.
	float GetThrustFraction()
	{
		if (!m_bIsEngineOn)
			return 0;
		float spool = 1;
		if (m_fMinRPM > 0)
		{
			spool = Math.Min(m_fRPM / m_fMinRPM, 1);
			spool *= spool;
		}
		if (HasPitch() && m_fMaxPitch > m_fIdlePitch)
		{
			if (m_fReverseThrust > 0 && m_fPitch < m_fIdlePitch)
				return -m_fReverseThrust * ReverseBite() * spool;
			// spooling up (a start, or a restart with the blades sweeping out of feather): no pull before idle RPM, as
			// the power is held at idle until then anyway
			if (!IsAtIdle())
				return 0;
			float pitchFrac = Math.Clamp((m_fPitch - m_fIdlePitch) / (m_fMaxPitch - m_fIdlePitch), 0, 1);
			// past the highest working pitch toward feather the blades turn edge-on: no pull at feather (the start-up,
			// with the blades still coming out of feather, pulled up to a quarter of full thrust at zero power)
			if (m_fFeatherPitch > m_fMaxPitch && m_fPitch > m_fMaxPitch)
				pitchFrac *= Math.Clamp((m_fFeatherPitch - m_fPitch) / (m_fFeatherPitch - m_fMaxPitch), 0, 1);
			// never more than the engine puts out: restarted while still turning fast, the blades swept from feather through
			// full pitch on their way to idle and pulled at full power for a moment
			return Math.Min(pitchFrac, Math.Max(m_fPower, 0)) * spool;
		}
		if (m_fPower < 0)
			return -m_fReverseThrust * GetReverse() * spool;
		return m_fPower * spool;
	}

	//! Throttle as set (lever position), before the engine spools to it
	float GetThrottle()
	{
		return m_fThrottle;
	}

	//! Spooled throttle, -1..m_fMaxThrottle: what RPM, blade pitch and thrust follow
	float GetPower()
	{
		return m_fPower;
	}

	//! RPM, power and blade angle of an engine that has been running at the current throttle
	protected void TakeRunningSpeed()
	{
		m_fPower = Math.Clamp(m_fThrottle, 0, 1);
		m_fRPM = m_fMinRPM + (m_fMaxRPM - m_fMinRPM) * m_fPower;
		if (m_fMaxPitch > m_fIdlePitch)
			m_fPitch = m_fIdlePitch + (m_fMaxPitch - m_fIdlePitch) * m_fPower;
	}

	//! Moves m_fRPM toward its target: spools up to idle after start, follows the spooled power, winds down after shutdown
	protected void UpdateRPM(float timeSlice)
	{
		float target;
		if (m_bIsEngineOn)
			target = m_fMinRPM + (m_fMaxRPM - m_fMinRPM) * Math.Max(m_fPower, GetReverse());
		// in the running range RPM is set by the spooled power itself, with no second lag
		if (m_bIsEngineOn && m_fRPM >= m_fMinRPM * 0.98)
		{
			m_fRPM = target;
			return;
		}

		if (!m_bIsEngineOn && IsFailed() && m_fFailSpinDownTime > 0)
		{
			// seized: down from wherever it was over m_fFailSpinDownTime
			m_fRPM = Math.Max(m_fRPM - Math.Max(m_fMaxRPM, m_fMinRPM) / m_fFailSpinDownTime * timeSlice, 0);
			return;
		}

		float time;
		if (m_fRPM < target && m_fRPM < m_fMinRPM)
			time = m_fSpinUpTime;			// starting
		else if (m_fRPM > target && !m_bIsEngineOn && m_fRPM <= m_fMinRPM)
			time = m_fSpinDownTime;			// winding down after shutdown
		else
			time = m_fThrottleResponseTime;	// throttle changes
		
		float range = m_fMinRPM;
		if (time == m_fThrottleResponseTime)
			range = Math.AbsFloat(m_fMaxRPM - m_fMinRPM);
		
		if (time <= 0 || range <= 0)
		{
			m_fRPM = target;
			return;
		}
		
		float step = range / time * timeSlice;
		if (m_fRPM < target)
			m_fRPM = Math.Min(m_fRPM + step, target);
		else
			m_fRPM = Math.Max(m_fRPM - step, target);
	}
	
	//! Turns the propeller blades toward their target angle: feathered when the engine is off, idle to max pitch with the throttle when it runs
	protected void UpdatePitch(float timeSlice)
	{
		if (m_iPitchSignal == -1)
			return;

		float target = m_fFeatherPitch;
		if (m_bIsEngineOn && m_fPower < 0)
			target = m_fIdlePitch + (m_fReversePitch - m_fIdlePitch) * Math.Min(-m_fPower, 1);	// flattening, then reverse
		else if (m_bIsEngineOn)
			target = m_fIdlePitch + (m_fMaxPitch - m_fIdlePitch) * Math.Clamp(m_fPower, 0, 1);

		if (m_fPitchRate <= 0)
			m_fPitch = target;
		else if (m_fPitch < target)
			m_fPitch = Math.Min(m_fPitch + m_fPitchRate * timeSlice, target);
		else
			m_fPitch = Math.Max(m_fPitch - m_fPitchRate * timeSlice, target);

		m_SignalManager.SetSignalValue(m_iPitchSignal, m_fPitch);
	}

	//! Blade angle in degrees (feathered when the engine is off); 0 when the engine has no pitch set up
	float GetPitch()
	{
		return m_fPitch;
	}

	//! True when the engine drives a PropPitch signal (m_fFeatherPitch set)
	bool HasPitch()
	{
		return m_iPitchSignal != -1;
	}

	float GetIdlePitch()
	{
		return m_fIdlePitch;
	}

	float GetMaxPitch()
	{
		return m_fMaxPitch;
	}

	//! How hard the propeller is working, 0..1: blade angle from idle to max pitch, scaled by (RPM / idle RPM)^2
	//! as the blade's air load grows with the square of its speed. 0 with the engine off (windmilling or feathering).
	float GetPropLoad()
	{
		if (!m_bIsEngineOn || !HasPitch() || m_fMaxPitch <= m_fIdlePitch || m_fMinRPM <= 0)
			return 0;

		float bite = Math.Clamp((m_fPitch - m_fIdlePitch) / (m_fMaxPitch - m_fIdlePitch), 0, 1);
		if (m_fReverseThrust > 0 && m_fPitch < m_fIdlePitch)
			bite = ReverseBite();
		float speed = Math.Min(m_fRPM / m_fMinRPM, 1);
		return bite * speed * speed;
	}

	//! How far into reverse the throttle is, 0 at ground idle and above, 1 at full reverse
	float GetReverse()
	{
		if (m_fReverseThrust <= 0 || m_fPower >= m_fGroundIdleInput || m_fGroundIdleInput <= -1)
			return 0;
		return Math.Clamp((m_fGroundIdleInput - m_fPower) / (1 + m_fGroundIdleInput), 0, 1);
	}

	//! How far the blades have turned from the ground idle angle to the reverse angle, 0..1 (1 without pitch set up)
	float ReverseBite()
	{
		if (!HasPitch())
			return 1;
		float groundIdlePitch = m_fIdlePitch + (m_fReversePitch - m_fIdlePitch) * -m_fGroundIdleInput;
		if (m_fReversePitch >= groundIdlePitch)
			return 1;
		return Math.Clamp((groundIdlePitch - m_fPitch) / (groundIdlePitch - m_fReversePitch), 0, 1);
	}

	//! True when this engine has a reverse range (m_fReverseThrust set)
	bool CanReverse()
	{
		return m_fReverseThrust > 0;
	}

	//! Current (spooled) RPM; 0 when stopped
	float GetRPM()
	{
		return m_fRPM;
	}
	
	float GetMinRPM()
	{
		return m_fMinRPM;
	}
	
	float GetMaxRPM()
	{
		return m_fMaxRPM;
	}
	
	bool GetEngineStatus()
	{
		return m_bIsEngineOn;
	}

	//! Running and spooled up to idle (m_fSpinUpTime after the start): only from here does it give thrust
	bool IsAtIdle()
	{
		return m_bIsEngineOn && m_fRPM >= m_fMinRPM * 0.98;
	}

	//! Damage to the engine, 0 (intact) .. 1 (destroyed): health lost from the m_sHitzone hit zone; 0 without one
	float GetDamage()
	{
		if (!m_HitZone)
			return 0;
		if (m_HitZone.GetDamageState() == EDamageState.DESTROYED)
			return 1;
		return Math.Clamp(1 - m_HitZone.GetHealthScaled(), 0, 1);
	}

	//! True once the whole aircraft is destroyed: every engine stops at once and cannot be started
	bool IsWrecked()
	{
		return m_DamageManager && m_DamageManager.GetState() == EDamageState.DESTROYED;
	}

	//! True once damage reaches m_fFailDamage, or the engine has been flooded: the engine stops and cannot be started
	bool IsFailed()
	{
		return m_bFlooded || (m_HitZone && GetDamage() >= m_fFailDamage);
	}

	//! Authority: the engine went under water (ditching). It stops and never starts again; the engine state replicates.
	void Flood()
	{
		if (m_bFlooded || !Replication.IsServer())
			return;
		m_bFlooded = true;
		Replication.BumpMe();
	}

	bool IsFlooded()
	{
		return m_bFlooded;
	}
	[RplProp()]
	protected bool m_bFlooded;

	float GetFailDamage()
	{
		return m_fFailDamage;
	}

	//! True when this engine burns fuel (m_fFuelBurnIdle or m_fFuelBurnMax set) and the vehicle has a fuel manager
	bool UsesFuel()
	{
		return m_FuelManager && (m_fFuelBurnIdle > 0 || m_fFuelBurnMax > 0);
	}

	//! False when the engine uses fuel and every tank is dry
	bool HasFuel()
	{
		return !UsesFuel() || m_FuelManager.GetTotalFuel() > 0.01;
	}

	//! Litres per hour at the current power (before the global consumption scale); 0 when off
	float GetFuelFlow()
	{
		if (!m_bIsEngineOn)
			return 0;
		return FuelFlowAtPower(m_fPower);
	}

	//! Litres per hour for flight planning, independent of the current throttle and engine switch.
	float FuelFlowAtPower(float power)
	{
		if (!UsesFuel())
			return 0;
		return m_fFuelBurnIdle + (m_fFuelBurnMax - m_fFuelBurnIdle) * Math.Min(Math.AbsFloat(power), 1);
	}

	protected float m_fPowerSum;	// power told since the last settlement, times s
	protected float m_fPowerTime;	// s

	//! Flown on a player's machine, its throttle is what that machine says. The way the aircraft moved since the last call
	//! needed at least this power on average: the fuel for what is missing is burnt too.
	void SettlePower(float least)
	{
		if (m_fPowerTime > 0 && m_bIsEngineOn && UsesFuel())
			m_fFuelPending += Math.Max(least - m_fPowerSum / m_fPowerTime, 0) * (m_fFuelBurnMax - m_fFuelBurnIdle) * SCR_FuelConsumptionComponent.GetGlobalFuelConsumptionScale() * m_fPowerTime / 3600;
		m_fPowerSum = 0;
		m_fPowerTime = 0;
	}

	//! Adds up the fuel this engine burns and takes it from the tanks every FUEL_INTERVAL seconds (and when the engine
	//! stops), not every frame: each take changes every tank and fires its events. The engines take turns (offset by
	//! engine index). True when it took fuel and the tanks are now dry.
	protected bool BurnFuel(float timeSlice)
	{
		if (!UsesFuel())
			return false;
		if (m_bIsEngineOn)
		{
			m_fFuelPending += GetFuelFlow() * SCR_FuelConsumptionComponent.GetGlobalFuelConsumptionScale() * timeSlice / 3600;
			m_fPowerSum += Math.Min(Math.AbsFloat(m_fPower), 1) * timeSlice;
			m_fPowerTime += timeSlice;
			if (!m_FuelController)
				m_FuelController = ADM_AirplaneControllerComponent.Cast(GetOwner().FindComponent(ADM_AirplaneControllerComponent));
			if (m_FuelController)
				m_FuelController.GetLeastPower();
		}
		m_fFuelTimer += timeSlice;
		if (m_bIsEngineOn && m_fFuelTimer < FUEL_INTERVAL)
			return false;
		m_fFuelTimer = 0;	// next take one interval from now
		if (m_fFuelPending <= 0)
			return false;
		float litres = m_fFuelPending;
		m_fFuelPending = 0;
		TakeFuel(litres);
		return !HasFuel();
	}
	protected ADM_AirplaneControllerComponent m_FuelController;
	protected const float FUEL_INTERVAL = 0.5;
	protected float m_fFuelPending;		// litres burned since the last take
	protected float m_fFuelTimer;

	//! Takes litres from every tank that still has some, in proportion to what each holds
	protected void TakeFuel(float litres)
	{
		m_aFuelNodes.Clear();
		m_FuelManager.GetFuelNodesList(m_aFuelNodes);
		float total;
		foreach (BaseFuelNode node : m_aFuelNodes)
		{
			if (node)
				total += node.GetFuel();
		}
		if (total <= 0)
			return;
		foreach (BaseFuelNode node : m_aFuelNodes)
		{
			if (node && node.GetFuel() > 0)
				node.SetFuel(Math.Max(node.GetFuel() - litres * node.GetFuel() / total, 0));
		}
	}

	//! The engine's hit zone (m_sHitzone), null when none is set
	HitZone GetHitZone()
	{
		ResolveHitZone();
		return m_HitZone;
	}
	
	//! Other machines: started already running. Their next frame sets the running speed, as for an aircraft first seen
	//! with its engines on. (One that got the aircraft a moment before this went through a whole engine start in flight.)
	protected void OnHotStarted()
	{
		m_bFirstFrameDone = false;
	}

	//! Authority: the engine is already running at this throttle (an aircraft that starts in the air)
	void HotStart(float throttle)
	{
		if (IsFailed() || !HasFuel() || !Replication.IsServer() || R3D_EngineFireComponent.IsCutOff(GetOwner(), GetIndex()))
			return;
		m_bIsEngineOn = true;
		m_iHotStarts++;
		m_fThrottle = Math.Clamp(throttle, 0, m_fMaxThrottle);
		m_fPower = m_fThrottle;
		m_fRPM = m_fMinRPM + (m_fMaxRPM - m_fMinRPM) * m_fPower;
		if (m_fMaxPitch > m_fIdlePitch)
			m_fPitch = m_fIdlePitch + (m_fMaxPitch - m_fIdlePitch) * Math.Clamp(m_fPower, 0, 1);
		Replication.BumpMe();
	}

	//! Authority only: called by the controller, whose switches check whether it is allowed. Not a remote call.
	void SetEngineStatus(bool status)
	{
		if (m_RplComponent && m_RplComponent.IsProxy())
			return;
		if (status && (IsFailed() || !HasFuel() || R3D_EngineFireComponent.IsCutOff(GetOwner(), GetIndex())))
			return;	// a failed engine, or one without fuel, will not start
		m_bIsEngineOn = status;
		Replication.BumpMe();
	}
	
#ifdef WORKBENCH
	protected override void _WB_AfterWorldUpdate(IEntity owner, float timeSlice)
	{
		DrawDebug(owner);
	}
#endif
	
	#ifdef WORKBENCH
	void DrawDebug(IEntity owner)
	{
		if (!DiagMenu.GetBool(SCR_DebugMenuID.DEBUGUI_R3DCORE_AIRPLANES_SHOWPLANEDEBUG))
			return;
		
		if (!m_vThrustInfo)
			return;
		
		vector origin = owner.CoordToParent(m_vNozzleExit);
		Shape.CreateArrow(origin, origin + owner.VectorToParent(m_vExhaustDirection), 0.1, Color.RED, ShapeFlags.ONCE);
	}
	#endif	
}