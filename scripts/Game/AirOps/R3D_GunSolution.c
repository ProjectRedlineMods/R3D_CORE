// Arma Reforger (Enfusion) - R3D air missions: where a fixed gun's round fired now comes down, and where the rounds
// actually came down (R3D_AirAction_Attack, trigger held). Server only.

class R3D_GunSolution
{
	//! The selected weapon group's first weapon on the aircraft's rack: its muzzle position and barrel axis, world space
	static bool Muzzle(IEntity aircraft, out vector pos, out vector dir)
	{
		IEntity weapon = Weapon(aircraft);
		if (!weapon)
			return false;
		pos = weapon.GetOrigin();
		dir = weapon.GetTransformAxis(2);
		return dir.LengthSq() > 0.5;
	}

	static IEntity Weapon(IEntity aircraft)
	{
		SCR_FireModeManagerComponent fireModes;
		TurretControllerComponent rack = R3D_StoresFire.FindRack(aircraft, fireModes);
		if (!rack || !rack.GetWeaponManager() || !fireModes)
			return null;
		array<WeaponSlotComponent> slots = {};
		rack.GetWeaponManager().GetWeaponsSlots(slots);
		array<int> ids = {};
		fireModes.GetCurrentWeaponIndices(ids);
		if (ids.IsEmpty() || !slots.IsIndexValid(ids[0]))
			return null;
		return slots[ids[0]].GetWeaponEntity();
	}

	//! Where a round from p with velocity v comes down to the height groundY: gravity and air drag (deceleration
	//! drag * speed^2, as the shell's AirDrag), 20 ms steps, at most 8 s. tof: its time of flight (-1: not down)
	static vector PredictImpact(vector p, vector v, float drag, float groundY, out float tof)
	{
		const float DT = 0.02;
		tof = -1;
		for (float t = 0; t < 8; t += DT)
		{
			vector a = Vector(0, -9.81, 0) - v * (drag * v.Length());
			vector next = p + v * DT + a * (0.5 * DT * DT);
			if (next[1] <= groundY)
			{
				float k = (p[1] - groundY) / Math.Max(p[1] - next[1], 0.0001);
				tof = t + DT * k;
				return p + (next - p) * k;
			}
			p = next;
			v = v + a * DT;
		}
		return p;
	}

	//! The same path to the first ground or object it meets, such as a ridge or a house before the target. The first
	//! 60 m are not traced: that is the aircraft itself. False: nothing within 8 s.
	static bool TerrainImpact(BaseWorld world, vector p, vector v, float drag, out vector hit)
	{
		const float DT = 0.02;
		vector start = p;
		TraceParam trace = new TraceParam();
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS | TraceFlags.OCEAN;
		trace.LayerMask = EPhysicsLayerPresets.Projectile;
		for (float t = 0; t < 8; t += DT)
		{
			vector a = Vector(0, -9.81, 0) - v * (drag * v.Length());
			vector next = p + v * DT + a * (0.5 * DT * DT);
			if (vector.DistanceSq(p, start) > 3600)
			{
				trace.Start = p;
				trace.End = next;
				float part = world.TraceMove(trace, null);
				float above = p[1] - world.GetSurfaceY(p[0], p[2]);
				float below = world.GetSurfaceY(next[0], next[2]) - next[1];
				if (part >= 1 && below >= 0)
					part = Math.Clamp(above / Math.Max(above + below, 0.0001), 0, 1);	// the ground, had the trace missed it
				if (part < 1 || below >= 0)
				{
					hit = p + (next - p) * part;
					return true;
				}
			}
			p = next;
			v = v + a * DT;
		}
		return false;
	}
}

//! Follows some of the rounds the aircraft fires (every m_iEvery-th new round seen near it) to where they stop, and
//! compares that with the aim point and with the impact predicted at the shot (per pass: how far off the rounds came
//! down). The autopilot fires the rack directly, with no character shot event, so new rounds are found by a sphere query
//! around the aircraft each frame while the trigger is held.
class R3D_GunImpactTracker
{
	int m_iEvery = 5;
	bool m_bFiring;			//!< set by the attack: the trigger is held
	vector m_vPredictNow;	//!< set by the attack each update: the impact predicted for a round fired now
	protected IEntity m_Aircraft;
	protected R3D_AirMissionRun m_Run;
	protected float m_fScanUntil;
	protected ref array<IEntity> m_aSeen = {};		// rounds already counted (pruned as they go)
	protected ref array<IEntity> m_aRounds = {};
	protected ref array<vector> m_aLast = {};
	protected ref array<vector> m_aPrev = {};
	protected ref array<vector> m_aPredicted = {};
	protected ref array<vector> m_aImpacts = {};
	protected ref array<vector> m_aImpactPredicted = {};
	protected int m_iShot;
	protected int m_iFired;
	protected bool m_bRunning;

	void Start(IEntity aircraft, R3D_AirMissionRun run = null)
	{
		m_Aircraft = aircraft;
		m_Run = run;
		m_fScanUntil = 0;
		if (!m_bRunning)
		{
			m_bRunning = true;
			GetGame().GetCallqueue().CallLater(Frame, 0, true);
		}
	}

	//! A new pass: rounds still followed from the last one (spent, ricocheting far) are dropped
	void NewPass()
	{
		m_aRounds.Clear();
		m_aLast.Clear();
		m_aPrev.Clear();
		m_aPredicted.Clear();
		m_aImpacts.Clear();
		m_aImpactPredicted.Clear();
		m_iFired = 0;
	}

	void Stop()
	{
		if (m_bRunning)
			GetGame().GetCallqueue().Remove(Frame);
		m_bRunning = false;
	}

	void ~R3D_GunImpactTracker()
	{
		Stop();
	}

	//! A rack-fired round can name the mission aircraft instead of the AI
	//! pilot. The engine cannot use a vehicle as a character instigator.
	//! Repair only that aircraft's fallback, including its collision trigger.
	protected void RestorePilotCredit(IEntity projectile, ShellMoveComponent shell)
	{
		Instigator source = shell.GetInstigator();
		if (!source || source.GetInstigatorType() != InstigatorType.INSTIGATOR_OTHER || source.GetInstigatorEntity() != m_Aircraft)
			return;

		Vehicle aircraft = Vehicle.Cast(m_Aircraft);
		if (!aircraft)
			return;
		IEntity pilot = aircraft.GetPilot();
		if (!pilot)
			return;
		Instigator pilotCredit = Instigator.CreateInstigator(pilot);
		if (!pilotCredit || pilotCredit.GetInstigatorType() != InstigatorType.INSTIGATOR_AI)
			return;

		array<Managed> parts = {};
		projectile.FindComponents(BaseProjectileComponent, parts);
		foreach (Managed entry : parts)
		{
			BaseProjectileComponent part = BaseProjectileComponent.Cast(entry);
			if (!part)
				continue;
			Instigator owner = part.GetInstigator();
			if (owner && owner.GetInstigatorType() == InstigatorType.INSTIGATOR_OTHER && owner.GetInstigatorEntity() == m_Aircraft)
				owner.SetInstigator(pilot);
		}
	}

	protected bool OnRound(IEntity e)
	{
		if (!e || m_aSeen.Find(e) >= 0)
			return true;
		ShellMoveComponent shell = ShellMoveComponent.Cast(e.FindComponent(ShellMoveComponent));
		if (!shell)
			return true;
		// Dedicated servers can skip muzzle effects. Credit the pilot's own rounds before impact sampling.
		if (m_Run)
		{
			RestorePilotCredit(e, shell);
			m_Run.CreditGunRound(e, shell);
		}
		// this gun's: just out of the muzzle, ahead of the aircraft (not incoming fire or another aircraft's rounds)
		vector mp, md;
		if (!R3D_GunSolution.Muzzle(m_Aircraft, mp, md) || vector.Distance(e.GetOrigin(), mp) > 90 || vector.Dot(e.GetOrigin() - mp, md) < 0)
			return true;
		m_aSeen.Insert(e);
		m_iFired++;
		if ((m_iShot++ % m_iEvery) != 0)
			return true;
		m_aRounds.Insert(e);
		m_aLast.Insert(e.GetOrigin());
		m_aPrev.Insert(e.GetOrigin());
		m_aPredicted.Insert(m_vPredictNow);
		return true;
	}

	void Frame()
	{
		if (!m_Aircraft)
		{
			Stop();	// the aircraft is gone (mission over, deleted): nothing left to follow
			return;
		}
		// The rack can emit its last round a few frames after trigger release. Allow one mission tick.
		float now = m_Aircraft.GetWorld().GetWorldTime();
		if (m_bFiring)
			m_fScanUntil = now + 250;
		if (now < m_fScanUntil)
			m_Aircraft.GetWorld().QueryEntitiesBySphere(m_Aircraft.GetOrigin(), 120, OnRound, null, EQueryEntitiesFlags.DYNAMIC);
		for (int s = m_aSeen.Count() - 1; s >= 0; s--)
		{
			if (!m_aSeen[s])
				m_aSeen.Remove(s);
		}
		for (int i = m_aRounds.Count() - 1; i >= 0; i--)
		{
			IEntity r = m_aRounds[i];
			if (r)
			{
				m_aPrev[i] = m_aLast[i];
				m_aLast[i] = r.GetOrigin();
				continue;
			}
			// gone between frames: half a frame's flight on from where it was last seen
			m_aImpacts.Insert(m_aLast[i] + (m_aLast[i] - m_aPrev[i]) * 0.5);
			m_aPrev.Remove(i);
			m_aImpactPredicted.Insert(m_aPredicted[i]);
			m_aRounds.Remove(i);
			m_aLast.Remove(i);
			m_aPredicted.Remove(i);
		}
	}

	//! One line on the rounds that came down since the last report: median offset from the aim point along the attack
	//! direction (+: long) and to its right, how many came down within 15 / 30 / 60 m of it, and the median error of
	//! the prediction made at the shot. Clears them.
	vector m_vLastMedian;	//!< the last Report's median miss from the aim point (horizontal, world)
	int m_iLastCount;	//!< rounds it was worked out from

	string Report(vector aim, vector dir)
	{
		int n = m_aImpacts.Count();
		int fired = m_iFired;
		m_iFired = 0;
		m_iLastCount = n;
		m_vLastMedian = vector.Zero;
		if (n == 0)
			return string.Format("no rounds followed (%1 fired)", fired);
		dir[1] = 0;
		dir.Normalize();
		vector right = Vector(dir[2], 0, -dir[0]);
		array<float> along = {};
		array<float> side = {};
		array<float> pred = {};
		int in15, in30, in60;
		foreach (int i, vector p : m_aImpacts)
		{
			vector d = p - aim;
			d[1] = 0;
			along.Insert(vector.Dot(d, dir));
			side.Insert(vector.Dot(d, right));
			float r = d.Length();
			if (r <= 15)
				in15++;
			if (r <= 30)
				in30++;
			if (r <= 60)
				in60++;
			vector e = p - m_aImpactPredicted[i];
			e[1] = 0;
			pred.Insert(e.Length());
		}
		along.Sort();
		side.Sort();
		pred.Sort();
		m_aImpacts.Clear();
		m_aImpactPredicted.Clear();
		m_vLastMedian = dir * along[n / 2] + right * side[n / 2];
		return string.Format("%1 of %2 rounds followed: median %3 m long, %4 m right of the aim point; within 15 m %5, 30 m %6, 60 m %7; prediction off %8 m (median)", n, fired, Math.Round(along[n / 2]), Math.Round(side[n / 2]), in15, in30, in60, Math.Round(pred[n / 2]));
	}
}
