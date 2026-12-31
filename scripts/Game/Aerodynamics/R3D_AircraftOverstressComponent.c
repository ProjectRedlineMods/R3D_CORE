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

	[Attribute("0", UIWidgets.CheckBox, "Per wing (the main wing set up as a left and a right wing): the left and right wing each carry their own load (wing root bending, so a rolling pull can take one wing past the limit alone), worked out before the smoothing; past the limit that wing takes the damage, and hits on a wing damage it too. A damaged wing loses lift. Off: the airframe as one, as before", category: "Overstress")]
	protected bool m_bPerWing;

	[Attribute("0.6", UIWidgets.EditBox, "Per wing: share of a wing's lift lost when its damage is full", category: "Overstress")]
	protected float m_fWingLiftLoss;

	[Attribute("0.3", UIWidgets.EditBox, "Per wing: a wing's damage is full after this share of the airframe's health in hits on that wing", category: "Overstress")]
	protected float m_fWingHealthShare;

	[Attribute("1.5", UIWidgets.EditBox, "Per wing: hits further out than this from the centreline (m, sideways, model space) count for the wing on that side", category: "Overstress")]
	protected float m_fWingRootX;

	// per wing damage, 0..1, side 0 the wing at -x, 1 at +x (authority, sent to every machine)
	[RplProp()]
	protected ref array<float> m_aWingDamage = {0, 0};
	protected float m_fSideLoadSmooth[2] = {1, 1};
	protected float m_fUltimateTime[2];	// s each wing's unsmoothed load has stayed past the ultimate factor
	protected float m_fWingSent[2];		// wing damage last sent
	protected float m_fNextSend;		// world time, s: changes are sent at most every 0.25 s
	protected float m_fHullSeen = 1;	// the airframe's health last frame (a rise is a repair)

	[Attribute("0", UIWidgets.CheckBox, "Wing flex signals for the wing animation, only on the machine of a player aboard (pilot or crew): WingFlexL (the wing at model -x) and WingFlexR (+x), each the load that wing carries in g (1 in level flight, about 0 parked), through a spring so the wing swings and settles like a flexing wing. The prefab's animation turns weight-painted wing bones from them. Needs m_fGLimit set", category: "Wing flex")]
	protected bool m_bWingFlex;

	[Attribute("2", UIWidgets.EditBox, "Wing flex: the wing's own swing frequency, Hz (a long thin wing swings slower)", category: "Wing flex")]
	protected float m_fWingFlexHz;

	[Attribute("0.15", UIWidgets.EditBox, "Wing flex: damping of the swing, share of critical (0.1: rings a few times, 1: no overshoot)", category: "Wing flex")]
	protected float m_fWingFlexDamping;

	protected int m_iFlexSignal[2] = {-1, -1};
	protected float m_fFlex[2] = {1, 1};		// the flex signals' values, g
	protected float m_fFlexRate[2];			// and how fast they change, g/s
	protected bool m_bFlexAboard;
	protected bool m_bFlexCleared = true;
	protected float m_fFlexAboardAt = -1;	// world time of the last aboard check, s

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
	protected bool m_bBreakWaits;		// the break-up was off: once on again it counts after the load has been below it once

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (m_fGLimit <= 0)
			return;
		m_Sim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		if (m_Sim && m_fUltimateFactor > 0)
			SendUltimateLoads();
		m_Damage = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));
		if (m_Signals)
		{
			m_iLoadSignal = m_Signals.AddOrFindSignal("LoadFactor", 1);
			m_iWarnSignal = m_Signals.AddOrFindSignal("OverstressWarning", 0);
			m_iOverSignal = m_Signals.AddOrFindSignal("Overstress", 0);
			if (m_bWingFlex)
			{
				m_iFlexSignal[0] = m_Signals.AddOrFindSignal("WingFlexL", 1);
				m_iFlexSignal[1] = m_Signals.AddOrFindSignal("WingFlexR", 1);
			}
		}
		if (m_Sim)
			SetEventMask(owner, EntityEvent.FRAME);
		if (m_bPerWing && m_Damage)
			m_Damage.GetOnDamage().Insert(OnHit);
	}

	//------------------------------------------------------------------------------------------------
	//! Per wing (m_bPerWing)
	bool IsPerWing()
	{
		return m_bPerWing && m_fGLimit > 0;
	}

	//! Per wing: damage of the wing on one side (0: -x, 1: +x), 0..1
	float GetWingDamage(int side)
	{
		if (!m_bPerWing || !m_aWingDamage || side < 0 || side >= m_aWingDamage.Count())
			return 0;
		return m_aWingDamage[side];
	}

	//! Per wing: share of that wing's lift lost
	float GetWingLiftLoss(int side)
	{
		return Math.Clamp(m_fWingLiftLoss, 0, 0.95) * GetWingDamage(side);
	}

	//! Authority: a hit (any damage the damage manager handles) out on a wing damages that wing
	protected void OnHit(BaseDamageContext context)
	{
		if (!context || context.damageValue <= 0 || (m_Rpl && m_Rpl.IsProxy()) || !m_Damage)
			return;
		IEntity owner = GetOwner();
		vector local = owner.CoordToLocal(context.hitPosition);
		// near the centreline, or no real position (damage over time, fire): not a wing hit
		if (Math.AbsFloat(local[0]) <= m_fWingRootX || local.Length() > 60)
			return;
		// on a wing's own strip (not an engine, the tail or a gear leg out at the side)
		if (m_Sim && !m_Sim.IsOnMainWing(local, m_fWingRootX))
			return;
		HitZone hz = m_Damage.GetDefaultHitZone();
		if (!hz || hz.GetMaxHealth() <= 0)
			return;
		int side = 0;
		if (local[0] > 0)
			side = 1;
		AddWingDamage(side, context.damageValue / (hz.GetMaxHealth() * Math.Max(m_fWingHealthShare, 0.01)));
	}

	protected void AddWingDamage(int side, float amount)
	{
		m_aWingDamage[side] = Math.Clamp(m_aWingDamage[side] + amount, 0, 1);
		SendWingDamage();
	}

	//! Authority: any change is sent, at most every 0.25 s (and from the frame update, so the last change goes too)
	protected void SendWingDamage()
	{
		if (m_aWingDamage[0] == m_fWingSent[0] && m_aWingDamage[1] == m_fWingSent[1])
			return;
		float now = GetOwner().GetWorld().GetWorldTime() / 1000.0;
		if (now < m_fNextSend)
			return;
		m_fNextSend = now + 0.25;
		m_fWingSent[0] = m_aWingDamage[0];
		m_fWingSent[1] = m_aWingDamage[1];
		Replication.BumpMe();
	}

	//! Authority, per wing: a repair of the airframe (its health rising) repairs the wings by the same share of the
	//! damage it had; at full health they are whole again
	protected void RepairedCheck()
	{
		HitZone hz = m_Damage.GetDefaultHitZone();
		if (!hz)
			return;
		float h = hz.GetHealthScaled();
		// the baseline follows damage at once, and repairs once they add up past 0.1% (slow repairs count too)
		if (h < m_fHullSeen)
			m_fHullSeen = h;
		else if (h > m_fHullSeen + 0.001)
		{
			float keep = 0;
			if (h < 0.999 && m_fHullSeen < 1)
				keep = Math.Clamp((1 - h) / (1 - m_fHullSeen), 0, 1);
			m_aWingDamage[0] = m_aWingDamage[0] * keep;
			m_aWingDamage[1] = m_aWingDamage[1] * keep;
			m_fHullSeen = h;
		}
		SendWingDamage();
	}

	//! The limits the damage and its warning go by: the aircraft's, times the server's flight model. GetGLimit stays the
	//! aircraft's own: the stall guard and the AI pull no harder on a server that allows more
	protected float DamageLimit(float load)
	{
		float limit = m_fGLimit;
		if (load < 0)
			limit = GetNegativeGLimit();
		return limit * R3D_FlightModel.Get(R3D_EFlightOption.G_LIMIT);
	}

	protected void SendUltimateLoads()
	{
		m_Sim.SetUltimateLoads(m_fUltimateFactor * DamageLimit(1), m_fUltimateFactor * DamageLimit(-1));
	}

	protected ref array<float> m_aSteps = {};	// this frame's physics steps (ADM_FixedWingSimulation.TakeLoadSteps)

	//! Health owed for one step past the limit, as a share of all
	protected float Overload(float load, float dt)
	{
		float past = Math.AbsFloat(load) - Math.AbsFloat(DamageLimit(load));
		return Math.Max(past, 0) * m_fDamagePerGSecond * R3D_FlightModel.Get(R3D_EFlightOption.G_DAMAGE) * dt;
	}

	protected float Fraction(float load)
	{
		return load / DamageLimit(load);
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

	//! How far into the limit the damage goes by, 0..1+ (1 = at the positive or negative limit)
	float GetLimitFraction()
	{
		if (m_fGLimit <= 0)
			return 0;
		return Fraction(m_fLoad);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (m_fGLimit <= 0 || !m_Sim || timeSlice <= 0)
			return;
		// per wing, authority: repairs and sending the wing damage also while the aircraft sleeps
		if (m_bPerWing && m_Damage && (!m_Rpl || !m_Rpl.IsProxy()))
			RepairedCheck();
		Physics ph = owner.GetPhysics();
		if (!ph || !ph.IsActive())
		{
			// asleep (parked): the wings rest at their parked load, unmoving
			if (m_bWingFlex && m_Signals)
				RestWingFlex(owner, m_fLoad);
			return;
		}

		if (m_Damage && m_Damage.GetState() == EDamageState.DESTROYED)
		{
			ClearSignals();
			return;
		}

		// every physics step since the last frame (often several) for the time it lasted, so the same manoeuvre does the same
		// damage at any frame rate
		m_Sim.TakeLoadSteps(m_aSteps);
		// a frame between two steps deals nothing; only a copy that works out no loads of its own shows the shared one
		if (m_aSteps.IsEmpty() && m_Rpl && m_Rpl.IsProxy() && !m_Rpl.IsOwner())
		{
			// no step this frame (a light copy): the aircraft's, also for the wings, so a stale wing load does not linger
			for (int n = 0; n < 3; n++)
				m_aSteps.Insert(m_Sim.GetLoadFactor());
			m_aSteps.Insert(timeSlice);
		}
		float frac = GetLimitFraction();
		if (m_bPerWing)
			frac = Math.Max(frac, Math.Max(Fraction(m_fSideLoadSmooth[0]), Fraction(m_fSideLoadSmooth[1])));
		if (!m_aSteps.IsEmpty())
			frac = 0;
		float owed = 0;
		float wingOwed[2];
		wingOwed[0] = 0;
		wingOwed[1] = 0;
		for (int i = 0; i + 3 < m_aSteps.Count(); i += ADM_FixedWingSimulation.LOAD_STEP)
		{
			float dt = m_aSteps[i + 3];
			float k = 1;
			if (m_fSmoothing > 0)
				k = Math.Clamp(dt / (m_fSmoothing + dt), 0, 1);
			m_fLoad += (m_aSteps[i] - m_fLoad) * k;
			m_fPeakLoad = Math.Max(m_fPeakLoad, m_fLoad);
			frac = Math.Max(frac, GetLimitFraction());
			if (!m_bPerWing)
			{
				owed += Overload(m_fLoad, dt);
				continue;
			}
			float worse = 0;
			for (int w = 0; w < 2; w++)
			{
				m_fSideLoadSmooth[w] = m_fSideLoadSmooth[w] + (m_aSteps[i + 1 + w] - m_fSideLoadSmooth[w]) * k;
				frac = Math.Max(frac, Fraction(m_fSideLoadSmooth[w]));
				float share = Overload(m_fSideLoadSmooth[w], dt);
				wingOwed[w] = wingOwed[w] + share;
				worse = Math.Max(worse, share);
			}
			owed += worse;
		}
		// per wing: each wing's own load, the warning from the one further into its limit; the airframe breaks when
		// either wing's unsmoothed load stays past the ultimate factor two frames running (short peaks count)
		bool ultimate = false;
		if (m_bPerWing)
		{
			for (int s = 0; s < 2; s++)
			{
				float run;
				// past the ultimate factor for 0.05 s or more (the same at any frame rate), each wing on its own
				// timed in the physics steps themselves (a frame with no step keeps the time it had)
				if (m_fUltimateFactor > 0)
				{
					SendUltimateLoads();
					if (m_Sim.TakeUltimateRun(s, run))
						m_fUltimateTime[s] = run;
				}
				if (m_fUltimateTime[s] >= 0.05)
					ultimate = true;
			}
		}
		// the server's flight model: without damage and break-up the limit means nothing, so there is no warning either
		bool breaks = R3D_FlightModel.Get(R3D_EFlightOption.G_BREAKUP) > 0;
		bool matters = breaks || R3D_FlightModel.Get(R3D_EFlightOption.G_DAMAGE) > 0;
		bool warning = matters && frac >= m_fWarnFraction;
		bool over = matters && frac > 1;
		if (m_Signals)
		{
			m_Signals.SetSignalValue(m_iLoadSignal, m_fLoad);
			m_Signals.SetSignalValue(m_iWarnSignal, BoolToFloat(warning));
			m_Signals.SetSignalValue(m_iOverSignal, BoolToFloat(over));
		}
		if (m_bWingFlex && m_Signals)
			UpdateWingFlex(owner, timeSlice);
		if (warning && m_bPilotHint)
			HintPilot(owner, over, over && !m_bOver);
		if (over && !m_bOver)
			Print(string.Format("R3D_AircraftOverstressComponent: %1 past its g limit, %2 g (limit %3 / %4)", owner, m_fLoad.ToString(-1, 2), DamageLimit(1), DamageLimit(-1)), LogLevel.NORMAL);
		m_bWarning = warning;
		m_bOver = over;

		bool authority = !m_Rpl || !m_Rpl.IsProxy();
		if (!authority || !m_Damage || m_Damage.GetState() == EDamageState.DESTROYED)
			return;
		// per wing: the timed check of each wing's unsmoothed load; otherwise the smoothed load, as before
		if (m_bPerWing)
			frac = Math.Min(frac, m_fUltimateFactor - 0.001);
		bool past = m_fUltimateFactor > 0 && (frac >= m_fUltimateFactor || ultimate);
		if (!breaks)
			m_bBreakWaits = true;
		else if (!past && m_fUltimateTime[0] == 0 && m_fUltimateTime[1] == 0)
			m_bBreakWaits = false;
		if (past && !m_bBreakWaits)
		{
			Print(string.Format("R3D_AircraftOverstressComponent: %1 airframe broke at %2 g", owner, m_fLoad.ToString(-1, 2)), LogLevel.NORMAL);
			m_Damage.Kill(Instigator.CreateInstigator(null));
			return;
		}
		if (!over)
			return;
		// each wing past its own limit: that wing's damage, and the airframe's health by the worse one
		if (m_bPerWing)
		{
			for (int side = 0; side < 2; side++)
			{
				if (wingOwed[side] > 0)
					AddWingDamage(side, wingOwed[side] / Math.Max(m_fWingHealthShare, 0.01));
			}
		}
		m_fPendingDamage += owed;
		if (m_fPendingDamage >= 0.02)
		{
			DealDamage(owner, m_fPendingDamage);
			m_fPendingDamage = 0;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! m_bWingFlex: only for a player aboard this aircraft on this machine (pilot or crew; checked twice a second)
	protected bool LocalPlayerAboard(IEntity owner)
	{
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		if (m_fFlexAboardAt >= 0 && now >= m_fFlexAboardAt && now - m_fFlexAboardAt < 0.5)
			return m_bFlexAboard;
		m_fFlexAboardAt = now;
		m_bFlexAboard = false;
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (!me)
			return false;
		SCR_CompartmentAccessComponent acc = SCR_CompartmentAccessComponent.Cast(me.FindComponent(SCR_CompartmentAccessComponent));
		m_bFlexAboard = acc && acc.GetVehicle() && acc.GetVehicle().GetRootParent() == owner.GetRootParent();
		return m_bFlexAboard;
	}

	//! m_bWingFlex: each wing's load (per wing, or the aircraft's) through a spring of m_fWingFlexHz, m_fWingFlexDamping;
	//! worked out in implicit steps of at most 1/120 s, so it swings the same at any frame rate
	protected void UpdateWingFlex(IEntity owner, float timeSlice)
	{
		if (!LocalPlayerAboard(owner))
		{
			ResetWingFlex();
			return;
		}
		m_bFlexCleared = false;
		float w = 2 * Math.PI * Math.Clamp(m_fWingFlexHz, 0.2, 10);
		float z = Math.Clamp(m_fWingFlexDamping, 0, 2);
		float dt = Math.Min(timeSlice, 0.25);
		int steps = Math.Clamp(Math.Ceil(dt * 120), 1, 30);
		float h = dt / steps;
		// implicit (backward Euler) steps: stable at any step and stiffness
		float den = 1 + 2 * z * w * h + h * h * w * w;
		for (int s = 0; s < 2; s++)
		{
			float target = m_fLoad;
			if (m_bPerWing)
				target = m_fSideLoadSmooth[s];
			for (int k = 0; k < steps; k++)
			{
				m_fFlexRate[s] = (m_fFlexRate[s] + h * w * w * (target - m_fFlex[s])) / den;
				m_fFlex[s] = m_fFlex[s] + m_fFlexRate[s] * h;
			}
			m_Signals.SetSignalValue(m_iFlexSignal[s], m_fFlex[s]);
		}
	}

	protected void ClearSignals()
	{
		if (!m_Signals)
			return;
		m_Signals.SetSignalValue(m_iLoadSignal, 0);
		m_Signals.SetSignalValue(m_iWarnSignal, 0);
		m_Signals.SetSignalValue(m_iOverSignal, 0);
		ResetWingFlex();
	}

	//! Wing flex back to the model's own shape (1 g), as everyone else sees it
	protected void ResetWingFlex()
	{
		if (!m_bWingFlex || !m_Signals || m_bFlexCleared)
			return;
		m_bFlexCleared = true;
		for (int c = 0; c < 2; c++)
		{
			m_fFlex[c] = 1;
			m_fFlexRate[c] = 0;
			m_Signals.SetSignalValue(m_iFlexSignal[c], 1);
		}
	}

	//! Wing flex held still at a load (an aircraft asleep), for a player aboard
	protected void RestWingFlex(IEntity owner, float load)
	{
		if (!LocalPlayerAboard(owner))
		{
			ResetWingFlex();
			return;
		}
		m_bFlexCleared = false;
		for (int c = 0; c < 2; c++)
		{
			if (m_fFlex[c] == load && m_fFlexRate[c] == 0)
				continue;
			m_fFlex[c] = load;
			m_fFlexRate[c] = 0;
			m_Signals.SetSignalValue(m_iFlexSignal[c], load);
		}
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
		float limit = DamageLimit(m_fLoad);
		string text = string.Format("%1 g (limit %2 g)", m_fLoad.ToString(-1, 1), limit.ToString(-1, 1));
		if (over && R3D_FlightModel.Get(R3D_EFlightOption.G_DAMAGE) > 0)
			SCR_HintManagerComponent.ShowCustomHint(WidgetManager.Translate("#R3D-UI_AirframeDamage", text), "#R3D-UI_Overstress", 2, false);
		else
			SCR_HintManagerComponent.ShowCustomHint(text, "G LIMIT", 2, true);
	}
}
