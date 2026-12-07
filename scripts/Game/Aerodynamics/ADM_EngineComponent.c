[EntityEditorProps(category: "GameScripted/Aerodynamics", description: "")]
class ADM_EngineComponentClass: ScriptComponentClass
{
}

//! A brief explanation of what this component does.
//! The explanation can be spread across multiple lines.
//! This should help with quickly understanding the script's purpose.
class ADM_EngineComponent : ScriptComponent
{
	[Attribute()]
	protected int m_EngIndex;
	
	[Attribute()]
	protected ref PointInfo m_vThrustInfo;
	
	[Attribute()]
	protected float m_fMaxThrust;
	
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
	private SignalsManagerComponent m_SignalManager = null;
	private ADM_AirplaneInput m_input = null;
	private RplComponent m_RplComponent = null;
	private SCR_VehicleDamageManagerComponent m_DamageManager = null;
	private HitZone m_HitZone;
	
	private float m_fRotation = 0;
	private float m_fRPM;
	
	[RplProp()]
	private bool m_bIsEngineOn;
	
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
	
	// Seconds to go between m_fMinRPM and m_fMaxRPM when the throttle changes (0 = instant)
	[Attribute(defvalue: "0", params: "0 60 0.5", uiwidget: UIWidgets.Slider)]
	protected float m_fThrottleResponseTime;
	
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

	protected float m_fPitch;
	protected int m_iPitchSignal = -1;

	protected int m_iRotationSignal;
	protected int m_iEngineOnSignal;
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
		
		if (m_SignalManager) {
			m_iRotationSignal = m_SignalManager.AddOrFindMPSignal(string.Format("IntakeRotation%1", m_EngIndex), 1, 30, 0, SignalCompressionFunc.RotDEG);

			if (m_fFeatherPitch > 0)
			{
				m_fPitch = m_fFeatherPitch;
				m_iPitchSignal = m_SignalManager.AddOrFindMPSignal(string.Format("PropPitch%1", m_EngIndex), 0.5, 30, m_fPitch, SignalCompressionFunc.None);
			}
		}
	}
	
	int GetIndex()
	{
		return m_EngIndex;
	}
	
	override void EOnInit(IEntity owner)
	{
		m_HitZone = m_DamageManager.GetHitZoneByName(m_sHitzone);
	}
	
	void Simulate(IEntity owner, float timeSlice)
	{
		Physics physics = owner.GetPhysics();
		if (m_fThrottle <= 0 || m_fThrottle > 2 || !physics || !m_bIsEngineOn)
			return;
		
		vector thrust = -owner.VectorToParent(m_vExhaustDirection) * m_fMaxThrust * m_fThrottle;
		if (thrust.LengthSq() > 100)
			physics.ApplyImpulseAt(owner.CoordToParent(m_vNozzleExit), thrust * timeSlice);
	}
	
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		
		if (m_input) m_fThrottle = m_input.GetInput(ADM_InputType.Thrust);
		m_fThrottle = Math.Clamp(m_fThrottle, m_fMinThrottle, m_fMaxThrottle);
		
		UpdateRPM(timeSlice);
		UpdatePitch(timeSlice);
		if (m_fRPM > 0)
		{
			float turn = m_fRPM * 6 * timeSlice; // 1 rpm = 6 deg/s
			if (m_fMaxRotationPerFrame > 0)
				turn = Math.Min(turn, m_fMaxRotationPerFrame);
			
			m_fRotation = Math.Mod(m_fRotation + turn, 360);
			if (m_SignalManager)
				m_SignalManager.SetSignalValue(m_iRotationSignal, m_fRotation);
		}
		
		if (m_HitZone && m_HitZone.GetDamageState() == EDamageState.DESTROYED)
		{
			SetEngineStatus(false);
			Deactivate(owner);
		}
		
		#ifdef WORKBENCH
		DrawDebug(owner);
		#endif
	}
	
	//! Moves m_fRPM toward its target: spools up to idle after start, follows the throttle, winds down after shutdown
	protected void UpdateRPM(float timeSlice)
	{
		float target;
		if (m_bIsEngineOn)
			target = m_fMinRPM + (m_fMaxRPM - m_fMinRPM) * m_fThrottle;
		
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
		if (m_bIsEngineOn)
			target = m_fIdlePitch + (m_fMaxPitch - m_fIdlePitch) * Math.Clamp(m_fThrottle, 0, 1);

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
		float speed = Math.Min(m_fRPM / m_fMinRPM, 1);
		return bite * speed * speed;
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
	
	void SetEngineStatus(bool status)
	{
		Rpc(Rpc_Owner_SetEngineStatus, status);
	}
	
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	void Rpc_Owner_SetEngineStatus(bool status)
	{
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