//------------------------------------------------------------------------------------------------
//! An aircraft's electro-optical (TV) missile seeker picture and lock, as the AGM-65 Maverick's: the seeker head of
//! the missile on the rail looks along a line the pilot slews inside the gimbal limits (R3D_SeekerSlewX / Y), its
//! picture is shown on a cockpit screen (R3D_SeekerScreenComponent). The lock key (R3D_WeaponLock) locks onto what
//! is under the cross: a vehicle, which is then followed, or that point of the ground. Pressed again, or slewing,
//! breaks the lock; R3D_SeekerCage returns the line to boresight. A TV round launched while locked is handed the lock
//! and homes by itself from then on (fire and forget): the aircraft may turn away, and the seeker may be locked onto
//! the next target for the next round. Launched without a lock the round flies unguided.
//! The lock is the laser designator's held spot (same gimbal, range and line of sight checks, server-authoritative,
//! replicated); only the pilot's machine keeps the slewed angles and sends them with the lock request.
class R3D_TVSeekerComponentClass : R3D_LaserDesignatorComponentClass
{
}

class R3D_TVSeekerComponent : R3D_LaserDesignatorComponent
{
	[Attribute("6", UIWidgets.EditBox, "Slew rate at full deflection, degrees per second")]
	float m_fSlewRate;

	[Attribute("3", UIWidgets.EditBox, "Field of view of the seeker picture (vertical), degrees")]
	float m_fFieldOfView;

	protected float m_fAz;
	protected float m_fEl;
	protected bool m_bAnglesSet;
	protected bool m_bLocalPilot;
	protected float m_fPilotCheck;
	protected float m_fUnlockPending;	// s left waiting for the server to confirm a pilot's unlock (0: none)

	//------------------------------------------------------------------------------------------------
	//! Seeker line from the nose line, degrees right and up
	void GetSeekerAngles(out float az, out float el)
	{
		InitAngles();
		az = m_fAz;
		el = m_fEl;
	}

	bool IsLocked()
	{
		return IsLasing();
	}

	protected void InitAngles()
	{
		if (m_bAnglesSet)
			return;
		m_bAnglesSet = true;
		m_fAz = 0;
		m_fEl = m_fBoresightElevation;
	}

	//! World direction of the seeker line: at the lock, else as slewed
	override vector GetBoresight()
	{
		InitAngles();
		vector point, vel;
		if (m_bActive && GetGuidancePoint(point, vel))
		{
			vector d = point - GetOriginWorld();
			if (d.LengthSq() > 1)
				return d.Normalized();
		}
		float az = m_fAz * Math.DEG2RAD;
		float el = m_fEl * Math.DEG2RAD;
		float ce = Math.Cos(el);
		return GetOwner().VectorToParent(Vector(Math.Sin(az) * ce, Math.Sin(el), Math.Cos(az) * ce));
	}

	override protected bool HoldsWithoutRounds()
	{
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: a TV round leaving this aircraft takes the lock with it
	override protected void OnStoreLaunched(IEntity vehicle, IEntity projectile, IEntity store)
	{
		if (vehicle != GetOwner() || !projectile || !m_bActive)
			return;
		R3D_GuidedMissileComponent round = R3D_GuidedMissileComponent.Cast(projectile.FindComponent(R3D_GuidedMissileComponent));
		if (!round || round.m_eSeeker != R3D_ESeekerType.TV)
			return;
		if (m_TargetId.IsValid() && !m_Target)
			return;
		round.SetOwnTarget(m_Target, m_vSpot);
	}

	//------------------------------------------------------------------------------------------------
	//! Pilot's machine: lock what is under the cross, or break the lock
	void RequestLock()
	{
		InitAngles();
		Rpc(RpcAsk_Lock, m_fAz, m_fEl, !m_bActive);
	}

	//! Pilot's machine: line back to boresight, lock broken
	void RequestCage()
	{
		Unlock();
		m_fAz = 0;
		m_fEl = m_fBoresightElevation;
	}

	//! Pilot's machine: ask the server to drop the lock (once); until the answer arrives the angles stay the pilot's
	protected void Unlock()
	{
		if (m_bActive && m_fUnlockPending <= 0)
		{
			Rpc(RpcAsk_Lock, m_fAz, m_fEl, false);
			m_fUnlockPending = 1.0;
		}
	}

	//! Pilot's machine: slew by (right, up) degrees; breaks a lock
	void Slew(float dAz, float dEl)
	{
		InitAngles();
		Unlock();
		m_fAz = Math.Clamp(m_fAz + dAz, -m_fAzimuthLimit, m_fAzimuthLimit);
		m_fEl = Math.Clamp(m_fEl + dEl, -m_fElevationDown, m_fElevationUp);
	}

	//! Pilot's machine: point the seeker at a world point (slaved to a HUD mark, say), within the gimbal limits; breaks a lock
	void SlewTo(vector point)
	{
		InitAngles();
		Unlock();
		float az, el, range;
		Angles(point, az, el, range);
		m_fAz = Math.Clamp(az, -m_fAzimuthLimit, m_fAzimuthLimit);
		m_fEl = Math.Clamp(el, -m_fElevationDown, m_fElevationUp);
	}

	//! Server, for AI crews (R3D_AirAction_Attack): point the seeker at a world point and lock what is there; false
	//! when the point is outside the gimbal limits or nothing is in range
	bool ServerLockAt(vector point)
	{
		if (!IsAuthority())
			return false;
		float az, el, range;
		Angles(point, az, el, range);
		if (Math.AbsFloat(az) > m_fAzimuthLimit || el > m_fElevationUp || el < -m_fElevationDown)
			return false;
		m_bAnglesSet = true;
		m_fAz = az;
		m_fEl = el;
		Release();
		return Designate();
	}

	protected ref R3D_CallLimit m_LockLimit = new R3D_CallLimit(5, 10);	// each lock is a long trace here

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_Lock(float az, float el, bool lock)
	{
		if (!m_LockLimit.TakeNow() || !R3D_OwnerMoveCheck.IsUsableNumber(az) || !R3D_OwnerMoveCheck.IsUsableNumber(el))
			return;
		// the pilot of this aircraft, awake (letting go of a lock is always possible)
		Vehicle vehicle = Vehicle.Cast(GetOwner().GetRootParent());
		if (lock && (!vehicle || !R3D_CrewAccess.IsFit(vehicle.GetPilot())))
			return;
		m_bAnglesSet = true;
		m_fAz = Math.Clamp(az, -m_fAzimuthLimit, m_fAzimuthLimit);
		m_fEl = Math.Clamp(el, -m_fElevationDown, m_fElevationUp);
		Release();
		if (lock)
			Designate();
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		if (timeSlice <= 0 || System.IsConsoleApp())
			return;
		InitAngles();
		if (m_fUnlockPending > 0)
		{
			m_fUnlockPending -= timeSlice;
			if (!m_bActive)
				m_fUnlockPending = 0;	// the server dropped the lock
		}
		// while locked the slewed angles follow the lock, so a broken lock leaves the line where it was
		// (not while the pilot's unlock is on its way, or the cage/slew would be overwritten on a client)
		vector point, vel;
		if (m_bActive && m_fUnlockPending <= 0 && GetGuidancePoint(point, vel))
		{
			float az, el, range;
			Angles(point, az, el, range);
			m_fAz = az;
			m_fEl = el;
		}
		m_fPilotCheck -= timeSlice;
		if (m_fPilotCheck <= 0)
		{
			m_fPilotCheck = 0.5;
			m_bLocalPilot = IsLocalPilot();
		}
		if (!m_bLocalPilot)
			return;
		InputManager im = GetGame().GetInputManager();
		if (!im)
			return;
		float x = im.GetActionValue("R3D_SeekerSlewX");
		float y = im.GetActionValue("R3D_SeekerSlewY");
		if (Math.AbsFloat(x) > 0.05 || Math.AbsFloat(y) > 0.05)
			Slew(x * m_fSlewRate * timeSlice, y * m_fSlewRate * timeSlice);
		if (im.GetActionTriggered("R3D_WeaponLock"))
			RequestLock();
		if (im.GetActionTriggered("R3D_SeekerCage"))
			RequestCage();
	}

	//! The local player flies this aircraft
	bool IsLocalPilot()
	{
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (!me)
			return false;
		CompartmentAccessComponent access = CompartmentAccessComponent.Cast(me.FindComponent(CompartmentAccessComponent));
		if (!access)
			return false;
		BaseCompartmentSlot slot = access.GetCompartment();
		return slot && PilotCompartmentSlot.Cast(slot) && slot.GetOwner() && slot.GetOwner().GetRootParent() == GetOwner();
	}
}
