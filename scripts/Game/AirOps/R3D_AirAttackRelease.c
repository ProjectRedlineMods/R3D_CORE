//! Release: choosing the group, the trigger, and watching where it went
[BaseContainerProps(insertable: false)]
class R3D_AirAttackRelease : R3D_AirAttackTargets
{
	[Attribute("0", UIWidgets.ComboBox, "How the weapon group is fired", "", ParamEnumArray.FromEnum(R3D_EAirAttackWeapon))]
	R3D_EAirAttackWeapon m_eWeapon;

	[Attribute("", UIWidgets.ResourceNamePicker, "Single press: required store prefab on the selected stations (empty accepts any)", "et")]
	ResourceName m_sStorePrefab;

	[Attribute("2400", UIWidgets.EditBox, "Firing window: farthest slant range, metres (single press: the release range)")]
	float m_fFireMax;

	[Attribute("", UIWidgets.EditBox, "Vehicles: weapon group (name contains this) fired once a pass with the aircraft's TV seeker locked on the vehicle; empty: the gun only")]
	string m_sMissileGroup;

	[Attribute("2", UIWidgets.EditBox, "Most missiles fired in this attack")]
	int m_iMissiles;

	[Attribute("5000", UIWidgets.EditBox, "Missiles: lock and fire from this slant range in, metres")]
	float m_fMissileMax;

	[Attribute("1500", UIWidgets.EditBox, "Missiles: not closer than this, metres")]
	float m_fMissileMin;

	[Attribute("0", UIWidgets.EditBox, "Trigger held: the gun's muzzle speed, m/s (its shell's InitSpeed), for where the rounds come down (0: aim along the nose line)")]
	float m_fGunSpeed;

	[Attribute("0", UIWidgets.EditBox, "Trigger held: the gun shell's AirDrag (deceleration per speed squared)")]
	float m_fGunDrag;

	protected ref R3D_GunImpactTracker m_Impacts;
	protected bool m_bGunAimed;		// the miss is the predicted impact's (else the nose line's)
	protected bool m_bPointGun;		// planned flight, fixed point and prediction enabled
	protected vector m_vPassCorr;	// aim point shift from the earlier passes' misses (horizontal)
	protected vector m_vGunOffset;	// steering offset from the predicted direction relative to the flight path
	protected vector m_vGunTrim;	// remaining predicted miss trimmed out this pass, in horizontal metres
	protected vector m_vMissDbg;	// (log) the predicted impact's offset from the aim point, world x/z
	protected int m_iMissileGroup = -2;	// -2 not looked up yet, -1 none
	protected bool m_bGuardHold;
	protected vector m_vBias;		// correction of the steered point, metres per metre of range (an angle: it holds as the range closes)
	protected float m_fBurstUntil;
	protected vector m_vHit;		// NoseMiss: where a round fired now comes down
	protected bool m_bHitKnown;		// m_vHit is worked out (nose below the horizon, the rounds reach the ground)
	static const float SMOKE_MARGIN = 15;	// allowance for the spread of a burst around its predicted impact, metres

	//! The autopilot points the flight path; the fixed gun points along the nose, which sits above the flight
	//! path. The point handed to the autopilot is lowered by that angle, so the nose ends up on m_vAim.
	protected vector NoseOnAim(IEntity aircraft)
	{
		Physics ph = aircraft.GetPhysics();
		if (!ph || m_eWeapon != R3D_EAirAttackWeapon.TRIGGER_HELD)
			return m_vAim;
		vector v = ph.GetVelocity();
		if (v.Length() < 10)
			return m_vAim;
		if (m_bGunAimed)
			return m_vAim + m_vPassCorr - m_vGunOffset;	// the gun solution's (NoseMiss): the rounds come down on the aim point
		// the nose's offset from the flight path (up and sideways), carried out to the target's range
		vector nose = aircraft.GetTransformAxis(2);
		vector to = m_vAim - aircraft.GetOrigin();
		float range = to.Length();
		vector shift = (v.Normalized() - nose) * range;
		float most = range * Math.Tan(15 * Math.DEG2RAD);
		if (shift.Length() > most)
			shift = shift.Normalized() * most;
		vector p = m_vAim + shift;
		return p;
	}

	//------------------------------------------------------------------------------------------------
	// Missile pass on a vehicle: the TV seeker is locked onto it inside m_fMissileMax, the missile group selected,
	// the trigger pressed once (the round homes by itself), then the gun group again for the rest of the dive.

	protected R3D_TVSeekerComponent Seeker(R3D_AirMissionRun run)
	{
		return R3D_TVSeekerComponent.Cast(run.GetAircraft().FindComponent(R3D_TVSeekerComponent));
	}

	//! Index of the weapon group whose name contains m_sMissileGroup (-1: none on this aircraft)
	protected int MissileGroup(R3D_AirMissionRun run)
	{
		if (m_iMissileGroup != -2)
			return m_iMissileGroup;
		m_iMissileGroup = -1;
		if (m_sMissileGroup.IsEmpty() || !run.GetAircraft())
			return -1;
		SCR_FireModeManagerComponent fireModes;
		R3D_StoresFire.FindRack(run.GetAircraft(), fireModes);
		FireModeManagerComponentClass data;
		if (fireModes)
			data = fireModes.GetPrefabData();
		if (!data)
			return -1;
		for (int i = 0; i < data.GetNumberOfWeaponsGroups(); i++)
		{
			if (data.GetWeaponsGroupName(i).Contains(m_sMissileGroup))
			{
				m_iMissileGroup = i;
				break;
			}
		}
		run.Log(string.Format("Attack: missile group '%1' is %2", m_sMissileGroup, m_iMissileGroup));
		return m_iMissileGroup;
	}

	override protected bool MissilesAvailable(R3D_AirMissionRun run)
	{
		int group = MissileGroup(run);
		if (group < 0 || m_iMissilesFired >= m_iMissiles)
			return false;
		return Seeker(run) && GroupLoaded(run, group);
	}

	override protected bool MissileTarget(R3D_AirMissionRun run)
	{
		return Vehicle.Cast(m_Target) && MissilesAvailable(run);
	}

	//! The rack really is on this group and has something left in it. A group change is only a request.
	protected static bool GroupReady(R3D_AirMissionRun run, int group, ResourceName storePrefab = "")
	{
		SCR_FireModeManagerComponent modes;
		if (!R3D_StoresFire.FindRack(run.GetAircraft(), modes) || !modes || group < 0)
			return false;
		FireModeManagerComponentClass data = modes.GetPrefabData();
		if (!data || group >= data.GetNumberOfWeaponsGroups())
			return false;
		array<int> wanted = {};
		array<int> current = {};
		data.GetWeaponIndices(group, wanted);
		modes.GetCurrentWeaponIndices(current);
		if (wanted.IsEmpty() || wanted.Count() != current.Count())
			return false;
		foreach (int id : wanted)
		{
			if (!current.Contains(id))
				return false;
		}
		return GroupLoaded(run, group, false, storePrefab);
	}

	protected IEntity m_LaunchFrom;	// waiting for this aircraft's missile to leave the rack

	//! The press is only a request. Count the missile when it really leaves.
	protected void WatchLaunch(IEntity aircraft)
	{
		UnwatchLaunch();
		m_LaunchFrom = aircraft;
		R3D_StoresFire.s_OnStoreLaunched.Insert(OnMissileLaunched);
	}

	protected void UnwatchLaunch()
	{
		m_LaunchFrom = null;
		R3D_StoresFire.s_OnStoreLaunched.Remove(OnMissileLaunched);
	}

	protected void OnMissileLaunched(IEntity aircraft, IEntity projectile, IEntity store)
	{
		if (!m_LaunchFrom || aircraft != m_LaunchFrom)
			return;
		m_iMissilesFired++;
		UnwatchLaunch();
	}

	protected bool MissileSelected()
	{
		return m_iMissileStep == 1 || m_iMissileStep == 2;
	}

	//! Pull-out, a broken lock and a normal release all give the rack back to the primary group.
	protected void ReleaseWeapons(R3D_AirMissionRun run)
	{
		if (!MissileSelected())
		{
			Trigger(run, false);
			return;
		}
		if (run.GetInput())
			run.GetInput().SetAutopilotFire(false);
		m_iMissileStep = 3;
		SelectPrimary(run);
	}

	//! True while the missile sequence has the trigger (the gun waits)
	protected bool UpdateMissile(R3D_AirMissionRun run, float slant)
	{
		if (!m_bMissilePass || m_iMissileStep >= 3)
			return false;
		ADM_AirplaneInput input = run.GetInput();
		R3D_TVSeekerComponent seeker = Seeker(run);
		if (MissileSelected())
		{
			// A lock can disappear during the delay between group selection and the press.
			if (!input || m_bGuardHold || !seeker || !m_Target || IsDestroyed(m_Target) ||
				(m_iMissileStep == 1 && (seeker.GetTargetEntity() != m_Target || slant < m_fMissileMin || slant > m_fMissileMax)))
			{
				ReleaseWeapons(run);
				return true;	// wait a tick before the primary trigger can press again
			}
		}
		else if (m_bGuardHold || !input || !seeker || !m_Target || IsDestroyed(m_Target))
			return false;
		float now = run.Now();
		switch (m_iMissileStep)
		{
			case 0:
			{
				if (slant <= 0 || slant > m_fMissileMax || now < m_fMissileAt)
					return false;
				if (slant < m_fMissileMin)
				{
					m_iMissileStep = 3;	// too close by now: the gun only this pass
					return false;
				}
				m_fMissileAt = now + 0.5;
				vector spot = m_Target.GetOrigin() + "0 1 0";
				if (!seeker.ServerLockAt(spot) || seeker.GetTargetEntity() != m_Target)
					return false;
				// Stores fire on a rising edge. End any gun burst before the group changes.
				Trigger(run, false);
				m_fBurstUntil = 0;
				if (!input.SetAutopilotWeaponGroup(MissileGroup(run)))
				{
					m_iMissileStep = 3;
					return true;
				}
				m_iMissileStep = 1;
				m_fMissileAt = now + 0.4;
				return true;
			}
			case 1:
			{
				if (now < m_fMissileAt)
					return true;
				// A group request can be accepted while the rack is still on the gun.
				if (!R3D_StoresFire.HasGroupStores(run.GetAircraft()) || !GroupReady(run, MissileGroup(run)))
				{
					ReleaseWeapons(run);
					return true;
				}
				WatchLaunch(run.GetAircraft());
				input.SetAutopilotFire(true);
				RecordFiredPass();
				run.Log(string.Format("Attack: missile %1 of %2 fired at %3 m, locked on %4", m_iMissilesFired + 1, m_iMissiles, Math.Round(slant), m_Target));
				m_iMissileStep = 2;
				m_fMissileAt = now + 0.3;
				return true;
			}
			case 2:
			{
				if (now < m_fMissileAt)
					return true;
				ReleaseWeapons(run);
				return true;
			}
		}
		return false;
	}

	//! Only learn from a settled prediction. Early in the dive even a well aligned path can
	//! predict a miss of hundreds of metres. Add at most 10 m/s and bleed off old trim.
	protected void UpdateGunTrim(vector err, float dt)
	{
		m_vGunTrim = m_vGunTrim * (1 - 0.08 * dt);
		float miss = err.Length();
		if (miss > 60)
			return;
		if (miss > 25)
			err = err * (25 / miss);
		m_vGunTrim = m_vGunTrim + err * (0.4 * dt);
		if (m_vGunTrim.Length() > 40)
			m_vGunTrim = m_vGunTrim.Normalized() * 40;
	}

	//! The final leg can still be oblique. Use the current line to the mark so a large
	//! range error during turn-in cannot look like a sideways error. Keep the slow trim
	//! along that line only. AIM already integrates heading error, so give it a bounded
	//! proportional correction across the line, with no lateral history to unwind.
	protected vector UpdatePointGunTrim(vector to, vector err, float dt)
	{
		float blend = Math.Clamp((m_fFireMax + 1000 - to.Length()) / 500, 0, 1);
		to[1] = 0;
		float distance = to.Length();
		if (distance < 1)
		{
			m_vGunTrim = vector.Zero;
			return vector.Zero;
		}
		vector along = to.Normalized();
		vector right = Vector(along[2], 0, -along[0]);
		m_vGunTrim = along * vector.Dot(m_vGunTrim, along);
		UpdateGunTrim(along * vector.Dot(err, along), dt);

		// Fade in before the window and limit the extra steering angle to two degrees.
		float limit = distance * Math.Tan(2 * Math.DEG2RAD);
		float side = Math.Clamp(2.5 * vector.Dot(err, right), -limit, limit);
		return right * (side * blend);
	}

	//! Horizontal miss of the predicted impact when available, otherwise the nose line
	//! at aim height (-1 if too shallow).
	protected float NoseMiss(IEntity aircraft, float dt, out vector sideTrim)
	{
		sideTrim = vector.Zero;
		vector o = aircraft.GetOrigin();
		vector nose = aircraft.GetTransformAxis(2);
		m_bGunAimed = false;
		m_bHitKnown = false;
		m_vMissDbg = vector.Zero;
		if (nose[1] > -0.05)
			return -1;
		vector hit = o + nose * ((m_vAim[1] - o[1]) / nose[1]);
		// the gun: where a round fired now comes down (muzzle, its speed plus the aircraft's, gravity, drag), not the
		// straight nose line (the rounds fell short of it and carried the aircraft's own sideways drift)
		vector mp, md;
		if (m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD && m_fGunSpeed > 0 && !MissileSelected() && aircraft.GetPhysics() && R3D_GunSolution.Muzzle(aircraft, mp, md))	// (-r3dCasNoGunsight: the nose line, for comparison)
		{
			float tof;
			vector impact = R3D_GunSolution.PredictImpact(mp, aircraft.GetPhysics().GetVelocity() + md * m_fGunSpeed, m_fGunDrag, m_vAim[1], tof);
			m_bGunAimed = tof > 0 && !R3D_TestSwitch.IsOn("r3dCasNoGunsight");
			// for the friendly smoke: on the real terrain, and off the attack line too
			m_bHitKnown = m_fSmokeRadius > 0 && LandingPoint(aircraft, m_vHit);
			if (m_Impacts)
				m_Impacts.m_vPredictNow = impact;
			m_vMissDbg = impact - m_vAim;
			// the flight path's own ground point: the autopilot steers that, so it is sent the aim point less the
			// rounds' offset from it (gravity drop, the gun's angle to the path), worked out afresh every update
			vector vel = aircraft.GetPhysics().GetVelocity();
			// as an angle: the rounds' direction off the flight path's, taken off the line to the aim point. (As a
			// ground offset from where the path meets the ground it blew up on a shallow path: early in a long run-in
			// that point lay kilometres beyond, the capped offset pulled the steering hundreds of metres to the side
			// and passes 2-4 never came on the target.)
			// only once the path is near the target: far off, in the turn onto it, the rounds' bend swings with the bank and
			// the sideslip, the steering chased it and the path hung 10 deg off for the whole dive (passes 2-4 from a
			// racetrack turn-in). Until then the nose line steers, which converges
			if (m_bGunAimed && vel.Length() > 10)
			{
				float offPath = Math.Acos(Math.Clamp(vector.Dot(vel.Normalized(), (m_vAim - o).Normalized()), -1, 1)) * Math.RAD2DEG;
				if (offPath > 6)
					m_bGunAimed = false;
			}
			if (m_bGunAimed && vel.Length() > 10)
			{
				hit = impact;	// keep the nose intersection for both steering and firing until the solution is valid
				vector bend = (impact - o).Normalized() - vel.Normalized();
				if (bend.Length() > 0.26)
					bend = bend.Normalized() * 0.26;	// at most 15 deg
				vector toAim = m_vAim + m_vPassCorr - o;
				vector steerDir = (toAim.Normalized() - bend).Normalized();
				m_vGunOffset = m_vAim + m_vPassCorr - (o + steerDir * toAim.Length());
			}
			else
				m_bGunAimed = false;	// no fresh solution: the nose line instead
		}
		if (m_eWeapon != R3D_EAirAttackWeapon.TRIGGER_HELD)
		{
			m_vHit = hit;
			m_bHitKnown = true;
		}
		vector err = m_vAim - hit;
		if (m_bGunAimed)
			err = err + m_vPassCorr;	// the walked-on aim point
		err[1] = 0;
		if (m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD && vector.Distance(o, m_vAim) < m_fFireMax + 1500)
		{
			if (!m_bGunAimed)
			{
				float range = Math.Max(vector.Distance(o, m_vAim), 300);
				m_vBias = m_vBias + err * (0.15 / range);
				if (m_vBias.Length() > 0.1)
					m_vBias = m_vBias.Normalized() * 0.1;
			}
			else if (m_bPointGun)
				sideTrim = UpdatePointGunTrim(m_vAim - o, err, dt);
			else if (!m_bRadio)
				UpdateGunTrim(err, dt);
		}
		// On a fixed point the previous pass moves the steering request only. Judge the
		// current prediction against the same mark as the impact report.
		if (m_bPointGun && m_bGunAimed)
			return vector.DistanceXZ(hit, m_vAim);
		return err.Length();
	}

	//! Where a round fired now first meets the ground or an object
	protected bool LandingPoint(IEntity aircraft, out vector hit)
	{
		vector mp, md;
		if (m_fGunSpeed <= 0 || !aircraft || !aircraft.GetPhysics() || !R3D_GunSolution.Muzzle(aircraft, mp, md))
			return false;
		return R3D_GunSolution.TerrainImpact(aircraft.GetWorld(), mp, aircraft.GetPhysics().GetVelocity() + md * m_fGunSpeed, m_fGunDrag, hit);
	}

	protected R3D_AirMissionRun m_BurstRun;	// a burst with friendly smoke about, checked on every frame

	protected void WatchBurst(R3D_AirMissionRun run)
	{
		UnwatchBurst();
		if (!m_bRadio || m_fSmokeRadius <= 0 || m_eWeapon != R3D_EAirAttackWeapon.TRIGGER_HELD || MissileSelected())
			return;
		m_BurstRun = run;
		GetGame().GetCallqueue().CallLater(CheckBurst, 0, true);
	}

	protected void UnwatchBurst()
	{
		m_BurstRun = null;
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(CheckBurst);
	}

	//! The mission updates four times a second and the trigger stays held in between, while the nose moves on.
	protected void CheckBurst()
	{
		if (!m_BurstRun || !m_BurstRun.GetInput() || !m_BurstRun.GetInput().IsAutopilotFiring())
		{
			UnwatchBurst();
			return;
		}
		vector hit;
		if (LandingPoint(m_BurstRun.GetAircraft(), hit) && !ProtectedBySmoke(hit, SMOKE_MARGIN))
			return;
		m_fBurstUntil = 0;
		Trigger(m_BurstRun, false);
	}

	protected void Trigger(R3D_AirMissionRun run, bool held)
	{
		ADM_AirplaneInput input = run.GetInput();
		if (!input || input.IsAutopilotFiring() == held)
			return;
		// an order from a player for the gun must not release stores through a wrongly numbered weapon group
		input.SetAutopilotFire(held, m_bRadio && m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD && !MissileSelected());
		if (held)
			WatchBurst(run);
		else
			UnwatchBurst();
		if (m_Impacts)
			m_Impacts.m_bFiring = held;
		if (held)
		{
			RecordFiredPass();
			run.Log(string.Format("Attack: firing at %1 m, rounds %2", Math.Round(run.GetAutopilot().AimSlantRange()), RoundsLeft(run)));
		}
		else
			run.Log(string.Format("Attack: trigger released, rounds %1", RoundsLeft(run)));
	}

	//! Check the whole group without changing the rack selection. A spent station can have a loaded partner.
	//! gunsOnly: released stores (R3D_StoresFire) do not count
	protected static bool GroupLoaded(R3D_AirMissionRun run, int group, bool gunsOnly = false, ResourceName storePrefab = "")
	{
		SCR_FireModeManagerComponent modes;
		TurretControllerComponent rack = R3D_StoresFire.FindRack(run.GetAircraft(), modes);
		if (!rack || !rack.GetWeaponManager() || !modes || group < 0)
			return false;
		FireModeManagerComponentClass data = modes.GetPrefabData();
		if (!data || group >= data.GetNumberOfWeaponsGroups())
			return false;
		bool loaded;
		array<int> ids = {};
		data.GetWeaponIndices(group, ids);
		array<WeaponSlotComponent> slots = {};
		rack.GetWeaponManager().GetWeaponsSlots(slots);
		foreach (int id : ids)
		{
			if (!slots.IsIndexValid(id) || !slots[id].GetWeaponEntity())
				continue;
			BaseWeaponComponent weapon = BaseWeaponComponent.Cast(slots[id].GetWeaponEntity().FindComponent(BaseWeaponComponent));
			if (!weapon || !weapon.GetCurrentMuzzle())
				continue;
			BaseMuzzleComponent muzzle = weapon.GetCurrentMuzzle();
			// (one store in the group, spent or not, and the trigger releases stores, not the gun)
			if (gunsOnly && (RocketEjectorMuzzleComponent.Cast(muzzle) || MuzzleInMagComponent.Cast(muzzle)))
				return false;
			if (muzzle.GetAmmoCount() <= 0)
				continue;
			// A different loadout can put different stores in the same group. A press can fire any loaded station.
			if (!storePrefab.IsEmpty() && R3D_FlightProfiles.PrefabOf(slots[id].GetWeaponEntity()) != storePrefab)
				return false;
			loaded = true;
		}
		return loaded;
	}

	//! Rounds left in the selected group's first weapon (log)
	static int RoundsLeft(R3D_AirMissionRun run)
	{
		SCR_FireModeManagerComponent fireModes;
		TurretControllerComponent rack = R3D_StoresFire.FindRack(run.GetAircraft(), fireModes);
		if (!rack || !rack.GetWeaponManager() || !fireModes)
			return -1;
		array<WeaponSlotComponent> slots = {};
		rack.GetWeaponManager().GetWeaponsSlots(slots);
		array<int> ids = {};
		fireModes.GetCurrentWeaponIndices(ids);
		if (ids.IsEmpty() || !slots.IsIndexValid(ids[0]) || !slots[ids[0]].GetWeaponEntity())
			return -1;
		BaseWeaponComponent w = BaseWeaponComponent.Cast(slots[ids[0]].GetWeaponEntity().FindComponent(BaseWeaponComponent));
		if (!w || !w.GetCurrentMuzzle())
			return -1;
		return w.GetCurrentMuzzle().GetAmmoCount();
	}
}
