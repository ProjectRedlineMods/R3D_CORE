[ComponentEditorProps(category: "R3D/Aircraft", description: "Optional g limit: warns near it, damages the airframe above it, breaks it far above it")]
class R3D_AircraftOverstressComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Arma Reforger (Enfusion) R3D Core: an optional g limit for an aircraft. Add it to the vehicle prefab next to
//! ADM_FixedWingSimulation and set m_fGLimit; without the component, or with m_fGLimit 0, nothing changes.
//!
//! The load factor is the flight model's own (ADM_FixedWingSimulation.GetLoadFactor: the aerodynamic forces along the
//! aircraft's up axis over its weight), lightly smoothed. Every machine works it out from its own copy of the flight,
//! so the pilot's warning needs no network; the damage is dealt on the authority (it replicates). A frame component,
//! so passengers' and onlookers' machines (remote proxies) update the signals too.
//! Signals for the cockpit and sound: LoadFactor (g), OverstressWarning (1 from m_fWarnFraction of the limit),
//! Overstress (1 while past the limit). The local pilot also gets an on-screen warning.
class R3D_AircraftOverstressComponent : R3D_AircraftFrameComponent
{
	[Attribute("0", UIWidgets.EditBox, "Positive g limit; 0 = off (no warning, no damage)", category: "Overstress")]
	protected float m_fGLimit;

	[Attribute("0", UIWidgets.EditBox, "Negative g limit, as a negative number (e.g. -3); 0 = half the positive limit", category: "Overstress")]
	protected float m_fNegativeGLimit;

	[Attribute("0.9", UIWidgets.EditBox, "Warning from this share of the limit", category: "Overstress")]
	protected float m_fWarnFraction;

	[Attribute("0.08", UIWidgets.EditBox, "Share of the airframe's health lost per second for each g past the limit", category: "Overstress")]
	protected float m_fDamagePerGSecond;

	[Attribute("1.5", UIWidgets.EditBox, "At this many times the limit the airframe breaks at once (destroyed); 0 = never", category: "Overstress")]
	protected float m_fUltimateFactor;

	[Attribute("0.15", UIWidgets.EditBox, "Smoothing of the load factor, seconds", category: "Overstress")]
	protected float m_fSmoothing;

	[Attribute("1", UIWidgets.CheckBox, "Show the local pilot an OVERSTRESS warning on screen", category: "Overstress")]
	protected bool m_bPilotHint;

	protected ADM_FixedWingSimulation m_Sim;
	protected SCR_DamageManagerComponent m_Damage;
	protected SignalsManagerComponent m_Signals;
	protected RplComponent m_Rpl;
	protected int m_iLoadSignal = -1;
	protected int m_iWarnSignal = -1;
	protected int m_iOverSignal = -1;
	protected float m_fLoad = 1;
	protected float m_fPeakLoad;
	protected float m_fPendingDamage;	// share of health owed but not yet dealt (dealt in steps, not every frame)
	protected float m_fNextHint;
	protected bool m_bWarning;
	protected bool m_bOver;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (m_fGLimit <= 0)
			return;
		m_Sim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		m_Damage = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));
		if (m_Signals)
		{
			m_iLoadSignal = m_Signals.AddOrFindSignal("LoadFactor", 1);
			m_iWarnSignal = m_Signals.AddOrFindSignal("OverstressWarning", 0);
			m_iOverSignal = m_Signals.AddOrFindSignal("Overstress", 0);
		}
		if (m_Sim)
			SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	//! Positive limit, g (0 = off)
	float GetGLimit()
	{
		return m_fGLimit;
	}

	//! Negative limit, g (a negative number)
	float GetNegativeGLimit()
	{
		if (m_fNegativeGLimit < 0)
			return m_fNegativeGLimit;
		return -0.5 * m_fGLimit;
	}

	//! Smoothed load factor, g
	float GetLoadFactor()
	{
		return m_fLoad;
	}

	//! Highest smoothed load factor since the last ResetPeak, g (tests)
	float GetPeakLoadFactor()
	{
		return m_fPeakLoad;
	}

	void ResetPeak()
	{
		m_fPeakLoad = m_fLoad;
	}

	//! How far into the limit, 0..1+ (1 = at the positive or negative limit)
	float GetLimitFraction()
	{
		if (m_fGLimit <= 0)
			return 0;
		if (m_fLoad >= 0)
			return m_fLoad / m_fGLimit;
		return m_fLoad / GetNegativeGLimit();
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (m_fGLimit <= 0 || !m_Sim || timeSlice <= 0)
			return;
		Physics ph = owner.GetPhysics();
		if (!ph || !ph.IsActive())
			return;

		if (m_Damage && m_Damage.GetState() == EDamageState.DESTROYED)
		{
			ClearSignals();
			return;
		}

		// the physics steps of this frame (often several): the one furthest into its limit
		float sample = m_Sim.GetLoadFactor();
		float lo, hi;
		if (m_Sim.TakeLoadFactorRange(lo, hi))
		{
			if (hi / m_fGLimit >= lo / GetNegativeGLimit())
				sample = hi;
			else
				sample = lo;
		}
		float k = 1;
		if (m_fSmoothing > 0)
			k = Math.Clamp(timeSlice / (m_fSmoothing + timeSlice), 0, 1);
		m_fLoad += (sample - m_fLoad) * k;
		m_fPeakLoad = Math.Max(m_fPeakLoad, m_fLoad);

		float frac = GetLimitFraction();
		bool warning = frac >= m_fWarnFraction;
		bool over = frac > 1;
		if (m_Signals)
		{
			m_Signals.SetSignalValue(m_iLoadSignal, m_fLoad);
			m_Signals.SetSignalValue(m_iWarnSignal, BoolToFloat(warning));
			m_Signals.SetSignalValue(m_iOverSignal, BoolToFloat(over));
		}
		if (warning && m_bPilotHint)
			HintPilot(owner, over, over && !m_bOver);
		if (over && !m_bOver)
			Print(string.Format("R3D_AircraftOverstressComponent: %1 past its g limit, %2 g (limit %3 / %4)", owner, m_fLoad.ToString(-1, 2), m_fGLimit, GetNegativeGLimit()), LogLevel.NORMAL);
		m_bWarning = warning;
		m_bOver = over;

		bool authority = !m_Rpl || !m_Rpl.IsProxy();
		if (!authority || !m_Damage || m_Damage.GetState() == EDamageState.DESTROYED)
			return;
		if (m_fUltimateFactor > 0 && frac >= m_fUltimateFactor)
		{
			Print(string.Format("R3D_AircraftOverstressComponent: %1 airframe broke at %2 g", owner, m_fLoad.ToString(-1, 2)), LogLevel.NORMAL);
			m_Damage.Kill(Instigator.CreateInstigator(null));
			return;
		}
		if (!over)
			return;
		// g past the limit, in g: the positive or the negative side
		float pastG;
		if (m_fLoad > 0)
			pastG = m_fLoad - m_fGLimit;
		else
			pastG = GetNegativeGLimit() - m_fLoad;
		m_fPendingDamage += pastG * m_fDamagePerGSecond * timeSlice;
		if (m_fPendingDamage >= 0.02)
		{
			DealDamage(owner, m_fPendingDamage);
			m_fPendingDamage = 0;
		}
	}

	protected void ClearSignals()
	{
		if (!m_Signals)
			return;
		m_Signals.SetSignalValue(m_iLoadSignal, 0);
		m_Signals.SetSignalValue(m_iWarnSignal, 0);
		m_Signals.SetSignalValue(m_iOverSignal, 0);
	}

	protected static float BoolToFloat(bool b)
	{
		if (b)
			return 1;
		return 0;
	}

	//------------------------------------------------------------------------------------------------
	//! Authority: the airframe loses this share of its health
	protected void DealDamage(IEntity owner, float share)
	{
		HitZone hz = m_Damage.GetDefaultHitZone();
		if (!hz)
			return;
		vector hitPosDirNorm[3];
		hitPosDirNorm[0] = owner.GetOrigin();
		hitPosDirNorm[1] = owner.GetTransformAxis(1);
		hitPosDirNorm[2] = owner.GetTransformAxis(1);
		SCR_DamageContext context = new SCR_DamageContext(EDamageType.TRUE, hz.GetMaxHealth() * share, hitPosDirNorm, owner, hz, Instigator.CreateInstigator(null), null, -1, -1);
		m_Damage.HandleDamage(context);
	}

	//------------------------------------------------------------------------------------------------
	//! On the machine of the player flying it: an on-screen warning, at most every 2 s
	protected void HintPilot(IEntity owner, bool over, bool justOver)
	{
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		if (now < m_fNextHint && !justOver)
			return;
		Vehicle vehicle = Vehicle.Cast(owner);
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (!vehicle || !me || vehicle.GetPilot() != me)
			return;
		m_fNextHint = now + 2;
		float limit = m_fGLimit;
		if (m_fLoad < 0)
			limit = GetNegativeGLimit();
		string text = string.Format("%1 g (limit %2 g)", m_fLoad.ToString(-1, 1), limit.ToString(-1, 1));
		if (over)
			SCR_HintManagerComponent.ShowCustomHint(text + ": airframe damage", "OVERSTRESS", 2, false);
		else
			SCR_HintManagerComponent.ShowCustomHint(text, "G LIMIT", 2, true);
	}
}
