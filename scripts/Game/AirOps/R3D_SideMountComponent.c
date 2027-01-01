//! Arma Reforger. Optional server director. The aircraft's station order supplies
//! the faction, centre and selection. No client is allowed to request a shot.
class R3D_SideMountComponentClass : R3D_AircraftFrameComponentClass
{
}

class R3D_SideMountComponent : R3D_AircraftFrameComponent
{
	[Attribute()] protected ref array<ref R3D_SideMountConfig> m_aMounts;
	[Attribute()] protected float m_fSearchRadius;

	// Local angles and shot serial per slot. Serial changes restart moving parts.
	[RplProp()]
	protected ref array<vector> m_aPose = {};
	protected ref array<ref R3D_SideMount> m_aState = {};
	protected SlotManagerComponent m_Slots;
	protected Faction m_Faction;
	protected R3D_SideStationComponent m_Station;
	protected vector m_vPoint;
	protected bool m_bPoint;
	protected bool m_bActive;
	protected bool m_bTest;
	protected float m_fSearch;
	protected float m_fSync;
	protected float m_fSample;
	protected bool m_bBlocked;
	protected ref array<IEntity> m_aCandidates = {};

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!GetGame().InPlayMode() || !m_aMounts || m_aMounts.IsEmpty())
			return;
		m_Slots = SlotManagerComponent.Cast(owner.FindComponent(SlotManagerComponent));
		if (!m_Slots)
			return;
		m_Station = R3D_SideStationComponent.Cast(owner.FindComponent(R3D_SideStationComponent));
		m_bTest = R3D_TestSwitch.IsOn("r3dSideTest");
		foreach (R3D_SideMountConfig cfg : m_aMounts)
		{
			R3D_SideMount mount = new R3D_SideMount();
			mount.m_Config = cfg;
			m_aState.Insert(mount);
			if (Replication.IsServer())
			{
				m_aPose.Insert(vector.Zero);
				if (!cfg.m_bSensor)
					mount.m_Observer = new R3D_SideObservation();
			}
		}
		SetEventMask(owner, EntityEvent.FIXEDFRAME | EntityEvent.FRAME);
	}

	void SetOrder(vector point, bool fixedPoint, string factionKey, string slot)
	{
		if (!Replication.IsServer())
			return;
		ClearOrder();
		m_Faction = GetGame().GetFactionManager().GetFactionByKey(factionKey);
		m_vPoint = point;
		m_bPoint = fixedPoint;
		m_fSearch = 0;
		m_fSample = 0;
		m_bActive = m_Faction != null;
		foreach (R3D_SideMount mount : m_aState)
			mount.m_bSelected = slot.IsEmpty() || mount.m_Config.m_sSlot == slot;
		if (m_bTest)
			PrintFormat("R3DSIDE ORDER point=%1 fixed=%2 faction=%3 slot=%4 mounts=%5 active=%6", point, fixedPoint, factionKey, slot, m_aState.Count(), m_bActive);
	}

	void ClearOrder()
	{
		if (!Replication.IsServer())
			return;
		m_bActive = false;
		foreach (R3D_SideMount mount : m_aState)
		{
			mount.m_Target = null;
			mount.m_bSelected = false;
			mount.m_iBurst = 0;
		}
		m_aCandidates.Clear();
	}

	protected static Faction Side(IEntity e)
	{
		FactionAffiliationComponent fa = FactionAffiliationComponent.Cast(e.FindComponent(FactionAffiliationComponent));
		if (fa)
			return fa.GetAffiliatedFaction();
		return null;
	}

	protected static bool Destroyed(IEntity e)
	{
		SCR_DamageManagerComponent dm = SCR_DamageManagerComponent.Cast(e.FindComponent(SCR_DamageManagerComponent));
		return dm && dm.GetState() == EDamageState.DESTROYED;
	}

	protected bool Friendly(IEntity e)
	{
		if (!e || Destroyed(e))
			return false;
		Faction f = Side(e);
		return f && (f == m_Faction || m_Faction.IsFactionFriendly(f));
	}

	protected bool CheckFriendly(IEntity e)
	{
		if (!e)
			return true;
		if (ChimeraCharacter.Cast(e))
			m_bBlocked = Friendly(e);
		else if (Vehicle.Cast(e))
		{
			m_bBlocked = Friendly(e);
			BaseCompartmentManagerComponent seats = BaseCompartmentManagerComponent.Cast(e.FindComponent(BaseCompartmentManagerComponent));
			if (!m_bBlocked && seats)
			{
				array<BaseCompartmentSlot> list = {};
				seats.GetCompartments(list);
				foreach (BaseCompartmentSlot seat : list)
				{
					if (seat && Friendly(seat.GetOccupant()))
					{
						m_bBlocked = true;
						break;
					}
				}
			}
		}
		return !m_bBlocked;
	}

	protected bool ClearAt(vector p, float radius)
	{
		if (!m_Faction || radius <= 0)
			return false;
		m_bBlocked = false;
		GetOwner().GetWorld().QueryEntitiesBySphere(p, radius, CheckFriendly, null, EQueryEntitiesFlags.DYNAMIC);
		return !m_bBlocked;
	}

	protected bool Candidate(IEntity e)
	{
		if (e && (Vehicle.Cast(e) || ChimeraCharacter.Cast(e)))
			m_aCandidates.Insert(e);
		return true;
	}

	protected bool Eligible(IEntity e, int mask)
	{
		if (!e || Destroyed(e) || vector.DistanceXZ(e.GetOrigin(), m_vPoint) > m_fSearchRadius)
			return false;
		Faction f = Side(e);
		if (!f || !m_Faction.IsFactionEnemy(f))
			return false;
		if (Vehicle.Cast(e))
			return (mask & 2) != 0;
		ChimeraCharacter ch = ChimeraCharacter.Cast(e);
		return (mask & 1) != 0 && ch && !ch.IsInVehicle();
	}

	protected void Search()
	{
		m_aCandidates.Clear();
		GetOwner().GetWorld().QueryEntitiesBySphere(m_vPoint, m_fSearchRadius, Candidate, null, EQueryEntitiesFlags.DYNAMIC);
		foreach (R3D_SideMount mount : m_aState)
		{
			R3D_SideMountConfig cfg = mount.m_Config;
			if (!mount.m_bSelected || cfg.m_bSensor || (m_Station && m_Station.Holder(IndexOf(cfg.m_sSlot)) >= 0))
				continue;
			mount.m_Target = null;
			float best = m_fSearchRadius + 1;
			foreach (IEntity entity : m_aCandidates)
			{
				if (!Eligible(entity, cfg.m_iTargets))
					continue;
				float distance = vector.DistanceXZ(entity.GetOrigin(), m_vPoint);
				if (distance < best && ClearAt(entity.GetOrigin(), cfg.m_fSafety))
				{
					mount.m_Target = entity;
					best = distance;
				}
			}
		}
	}

	bool Bind(R3D_SideMount mount)
	{
		EntitySlotInfo slot = m_Slots.GetSlotByName(mount.m_Config.m_sSlot);
		return slot && mount.Bind(slot.GetAttachedEntity());
	}

	protected bool Aim(R3D_SideMount mount, Physics physics, float dt)
	{
		R3D_SideMountConfig cfg = mount.m_Config;
		vector aim = m_vPoint;
		vector velocity;
		if (!m_bPoint)
		{
			IEntity target = mount.m_Target;
			if (!Eligible(target, cfg.m_iTargets))
				return false;
			vector low, high;
			target.GetWorldBounds(low, high);
			aim = (low + high) * 0.5;
			if (target.GetPhysics())
				velocity = target.GetPhysics().GetVelocity();
		}
		mount.m_bHasAim = true;
		mount.m_bIn = mount.Solve(physics, aim, velocity, dt);
		// Recheck on the firing tick, including occupants and empty friendly vehicles.
		if (mount.m_bIn && mount.m_fWait < 0.00001)
		{
			mount.m_bSafe = mount.ClearBore(GetOwner()) && ClearAt(aim, cfg.m_fSafety);
			if (mount.m_bSafe && vector.DistanceSq(aim, mount.m_vIntercept) > 0.01)
				mount.m_bSafe = ClearAt(mount.m_vIntercept, cfg.m_fSafety);
		}
		return true;
	}

	int Count() { return m_aState.Count(); }

	R3D_SideMount At(int index)
	{
		if (m_aState.IsIndexValid(index))
			return m_aState[index];
		return null;
	}

	int IndexOf(string name)
	{
		foreach (int i, R3D_SideMount mount : m_aState)
			if (mount.m_Config.m_sSlot == name)
				return i;
		return -1;
	}

	vector Centre()
	{
		if (m_bActive)
			return m_vPoint;
		return vector.Zero;
	}

	bool IsLost()
	{
		return Destroyed(GetOwner());
	}

	void ChangeOwner(int index)
	{
		R3D_SideMount mount = At(index);
		if (!mount)
			return;
		mount.m_Target = null;
		mount.m_iBurst = 0;
		mount.m_vTrim = vector.Zero;
		mount.m_iEpoch++;
		mount.m_bHandover = true;
		m_fSearch = 0;
	}

	protected void Manual(R3D_SideMount mount, R3D_SideOperator op, Physics physics, float dt)
	{
		mount.m_bSafe = false;
		mount.m_iStatus = 5;
		if (!op || !op.m_bValid || !mount.Available())
		{
			if (mount.m_iAmmo == 0)
				mount.m_iStatus = 7;
			return;
		}
		vector motion;
		if (op.m_Vehicle && op.m_Vehicle.GetPhysics())
			motion = op.m_Vehicle.GetPhysics().GetVelocityAt(op.m_vAim);
		mount.m_bHasAim = true;
		mount.m_bIn = mount.Solve(physics, op.m_vAim, motion, dt, op.m_bLock);
		if (!mount.m_bIn || !op.m_bAligned)
		{
			if (mount.m_bIn)
				mount.m_iStatus = 1;
			return;
		}
		if (!mount.ClearBore(GetOwner()))
			return;
		mount.m_iStatus = 2;
		// The warning never overrides the bore or envelope checks.
		if (mount.m_fCheck <= 0)
		{
			mount.m_fCheck = 0.15;
			Faction previous = m_Faction;
			m_Faction = Side(op.m_User);
			if (!m_Faction)
				m_Faction = previous;
			mount.m_bWarning = !ClearAt(op.m_vAim, mount.m_Config.m_fSafety) || !ClearAt(mount.m_vIntercept, mount.m_Config.m_fSafety);
			m_Faction = previous;
		}
		if (mount.m_bWarning)
			mount.m_iStatus = 6;
		mount.m_bSafe = op.m_bTrigger;
	}

	protected void Sample(R3D_SideMount mount, bool bound)
	{
		int valid, safe, selected;
		if (mount.m_bIn)
			valid = 1;
		if (mount.m_bSafe)
			safe = 1;
		if (mount.m_bSelected || mount.m_iOperator >= 0)
			selected = 1;
		PrintFormat("R3DSIDE SAMPLE slot=%1 dt=%2 in=%3 safe=%4 selected=%5 bound=%6 ammo=%7 has=%8 operator=%9", mount.m_Config.m_sSlot, m_fSample, valid, safe, selected, bound, mount.m_iAmmo, mount.m_bHasAim, mount.m_iOperator);
		if (bound && selected != 0)
		{
			PrintFormat("R3DSIDE AIM slot=%1 want=%2 got=%3 dir=%4 gun=%5 trim=%6", mount.m_Config.m_sSlot, mount.m_vAngles, mount.m_Turret.GetAimingRotation(), mount.m_vDirection, mount.m_Gun.GetTransformAxis(2), mount.m_vTrim);
		}
	}

	protected void Fire(int index, R3D_SideMount mount, Physics physics)
	{
		vector dir = mount.m_vDirection;
		vector p = mount.m_Gun.GetOrigin() + dir * mount.m_Effects.m_fClearance;
		vector v = physics.GetVelocityAt(p);
		IEntity projectile = mount.Launch(GetOwner(), p, dir, v);
		if (!projectile)
			return;
		mount.Spent();
		mount.m_fCountdown = mount.m_fFlight;
		mount.m_Observer.Track(mount, projectile, p, mount.m_iOperator < 0 || m_Station.Locked(mount.m_iOperator));
		if (m_bTest)
			PrintFormat("R3DSIDE SHOT slot=%1 n=%2 operator=%3", mount.m_Config.m_sSlot, mount.m_iShots, mount.m_iOperator);
		Rpc(ShowShot, index, p, dir, v);
	}

	// The server already simulated the authoritative shot. Clients render
	// their own short-lived vanilla tracer and effects, as for native shells.
	[RplRpc(RplChannel.Unreliable, RplRcver.Broadcast)]
	protected void ShowShot(int index, vector p, vector dir, vector velocity)
	{
		if (Replication.IsServer() || !m_aState.IsIndexValid(index))
			return;
		R3D_SideMount mount = m_aState[index];
		if (Bind(mount))
			mount.Launch(GetOwner(), p, dir, velocity);
	}

	override protected void EOnFixedFrame(IEntity owner, float timeSlice)
	{
		if (!Replication.IsServer())
			return;
		Physics physics = owner.GetPhysics();
		if (m_bActive && (!physics || !m_Faction || Destroyed(owner)))
			ClearOrder();
		bool manual = m_Station && m_Station.Tick(timeSlice, physics && !Destroyed(owner));
		m_fSearch -= timeSlice;
		if (m_bActive && !m_bPoint && m_fSearch <= 0)
		{
			Search();
			m_fSearch = 0.4;
		}
		m_fSample += timeSlice;
		vector focus = m_vPoint;
		bool following;
		foreach (int n, R3D_SideMount mount : m_aState)
		{
			if (mount.m_Config.m_bSensor)
				continue;
			mount.m_Observer.Tick(owner.GetWorld(), timeSlice, m_bTest);
			mount.m_fCountdown = Math.Max(0, mount.m_fCountdown - timeSlice);
			mount.m_fCheck -= timeSlice;
			mount.m_iOperator = -1;
			if (manual)
				mount.m_iOperator = m_Station.Holder(n);
			if (!m_bActive && !manual)
			{
				mount.m_fWait = Math.Max(0, mount.m_fWait - timeSlice);
				continue;
			}
			bool bound = Bind(mount);
			mount.m_bIn = false;
			mount.m_bHasAim = false;
			mount.m_iStatus = 0;
			mount.m_iTurn = 0;
			if (bound)
			{
				mount.m_fWait = Math.Max(0, mount.m_fWait - timeSlice);
				if (mount.m_iOperator >= 0)
					Manual(mount, m_Station.Operator(mount.m_iOperator), physics, timeSlice);
				else if (m_bActive && mount.m_bSelected && mount.Available() && Aim(mount, physics, timeSlice))
				{
					if (mount.m_bIn && !mount.m_bSafe)
						mount.m_iStatus = 5;
					if (!following)
					{
						focus = mount.m_vAim;
						following = true;
					}
				}
				else
					mount.m_bSafe = false;
				if (mount.m_bIn && mount.m_bSafe && mount.m_fWait < 0.00001)
					Fire(n, mount, physics);
			}
			if (m_bTest && m_fSample >= 0.2)
				Sample(mount, bound);
		}
		if (!m_bActive && !manual)
		{
			m_fSample = 0;
			return;
		}
		foreach (R3D_SideMount sensor : m_aState)
		{
			if (!m_bActive || !sensor.m_Config.m_bSensor || (manual && m_Station.OwnsSensor(sensor.m_Config.m_sSlot)) || !Bind(sensor) || sensor.Occupied())
				continue;
			vector look = focus - sensor.m_Part.GetOrigin();
			bool ready = sensor.Point(look, timeSlice);
			if (m_bTest && m_fSample >= 0.2)
			{
				// Check the moving bone, not just the controller's desired angles.
				Animation anim = sensor.m_Part.GetAnimation();
				vector pitch[4];
				if (anim && anim.GetBoneMatrix(anim.GetBoneIndex("v_turret_pitch"), pitch))
				{
					vector axis = sensor.m_Part.VectorToParent(-pitch[2]).Normalized();
					float error = Math.Acos(Math.Clamp(vector.Dot(look.Normalized(), axis), -1, 1)) * Math.RAD2DEG;
					PrintFormat("R3DSIDE SENSOR slot=%1 ready=%2 degrees=%3", sensor.m_Config.m_sSlot, ready, error);
				}
			}
		}
		if (m_fSample >= 0.2)
			m_fSample = 0;
		m_fSync -= timeSlice;
		if (m_fSync > 0)
			return;
		m_fSync = 0.1;
		if (manual)
			m_Station.Sync(m_aState);
		foreach (int index, R3D_SideMount state : m_aState)
			m_aPose[index] = Vector(state.m_vAngles[0], state.m_vAngles[1], state.m_iShots);
		Replication.BumpMe();
	}

	override protected void EOnFrame(IEntity owner, float timeSlice)
	{
		foreach (int index, R3D_SideMount mount : m_aState)
		{
			if (!Replication.IsServer() && m_aPose.IsIndexValid(index) && Bind(mount) && !mount.Occupied())
			{
				vector pose = m_aPose[index];
				if (mount.m_bReceivedPose && mount.m_iShots != pose[2])
					mount.m_fAge = 0;
				mount.m_bReceivedPose = true;
				mount.m_iShots = pose[2];
				pose[2] = 0;
				mount.Apply(mount.m_vAngles + (pose - mount.m_vAngles) * Math.Min(1, timeSlice * 16));
			}
			mount.Animate(timeSlice);
		}
	}
}
