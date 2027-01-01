//! Arma Reforger. One independently directed turret per aircraft slot.
//! No defaults select an aircraft, a target, or a projectile.
[BaseContainerProps()]
class R3D_SideMountConfig
{
	[Attribute()] string m_sSlot;
	[Attribute()] bool m_bSensor;
	[Attribute("", UIWidgets.EditBox, "Local yaw limits in degrees (min max 0)")]
	vector m_vYaw;
	[Attribute("", UIWidgets.EditBox, "Local pitch limits in degrees (min max 0)")]
	vector m_vPitch;
	[Attribute()] float m_fSlew;
	[Attribute()] float m_fMinRange;
	[Attribute()] float m_fMaxRange;
	[Attribute()] float m_fSafety;
	[Attribute("0", UIWidgets.EditBox, "Loiter search mask (1 characters, 2 vehicles)")]
	int m_iTargets;
	[Attribute()] float m_fSpeed;
	[Attribute()] float m_fDrag;
	[Attribute("", UIWidgets.ResourceNamePicker, "Projectile launched from this slot", "et")]
	ResourceName m_sProjectile;
	[Attribute()] float m_fInterval;
	[Attribute()] int m_iBurst;
	[Attribute()] float m_fPause;
	[Attribute()] float m_fSpin;
	[Attribute()] float m_fStroke;
	[Attribute()] float m_fBack;
	[Attribute()] float m_fReturn;
}

class R3D_SideMuzzleComponentClass : ScriptComponentClass
{
}

//! AI presentation and clearance live on the part, independent of the future seat.
class R3D_SideMuzzleComponent : ScriptComponent
{
	[Attribute("0", UIWidgets.EditBox, "Forward offset beyond the muzzle (m)")]
	float m_fClearance;
	[Attribute("", UIWidgets.ResourceNamePicker, "Muzzle flash", "ptc")]
	ResourceName m_sFlash;
	[Attribute()] string m_sSound;
}

//! Per-airframe state, never kept on the shared prefab configuration.
class R3D_SideMount
{
	R3D_SideMountConfig m_Config;
	IEntity m_Part;
	TurretControllerComponent m_Control;
	TurretComponent m_Turret;
	BaseMuzzleComponent m_Muzzle;
	R3D_SideMuzzleComponent m_Effects;
	IEntity m_Gun;
	IEntity m_Target;
	vector m_vAngles;
	vector m_vYaw;
	vector m_vPitch;
	vector m_vAim;
	vector m_vIntercept;
	vector m_vTrim;
	int m_iOperator = -1;
	int m_iEpoch;
	bool m_bHandover;
	int m_iStatus;
	int m_iTurn;
	float m_fFlight;
	float m_fCountdown;
	float m_fCheck;
	bool m_bWarning;
	vector m_vDirection;
	bool m_bIn;
	bool m_bHasAim;
	bool m_bSafe;
	bool m_bSelected;
	bool m_bReceivedPose;
	ref Resource m_Resource;
	int m_iAmmo;
	int m_iShots;
	int m_iBurst;
	float m_fWait;

	float m_fAge = 10;
	float m_fSpin;
	float m_fTurn;
	TNodeId m_iBone = -1;
	vector m_vAxis;
	ref R3D_SideObservation m_Observer;

	bool Bind(IEntity part)
	{
		if (!part)
			return false;
		if (m_Part == part && m_Control && m_Turret && (m_Config.m_bSensor || (m_Muzzle && m_Gun && m_Effects)))
			return true;
		m_Part = part;
		m_Gun = null;
		m_Muzzle = null;
		m_iBone = -1;
		m_Control = TurretControllerComponent.Cast(part.FindComponent(TurretControllerComponent));
		if (!m_Control)
			return false;
		m_Turret = m_Control.GetTurretComponent();
		if (!m_Turret)
			return false;
		// The configured envelope may narrow the native part limits but never widen them.
		vector horizontal, vertical;
		m_Turret.GetAimingLimits(horizontal, vertical);
		m_vYaw = m_Config.m_vYaw;
		m_vPitch = m_Config.m_vPitch;
		if (horizontal[1] > horizontal[0] && vertical[1] > vertical[0])
		{
			m_vYaw = Vector(Math.Max(m_vYaw[0], horizontal[0]), Math.Min(m_vYaw[1], horizontal[1]), 0);
			m_vPitch = Vector(Math.Max(m_vPitch[0], -vertical[1]), Math.Min(m_vPitch[1], -vertical[0]), 0);
		}
		if (R3D_TestSwitch.IsOn("r3dSideTest"))
			PrintFormat("R3DSIDE LIMIT slot=%1 horizontal=%2 vertical=%3 yaw=%4 pitch=%5", m_Config.m_sSlot, horizontal, vertical, m_vYaw, m_vPitch);
		if (m_Config.m_bSensor)
			return true;
		m_Effects = R3D_SideMuzzleComponent.Cast(part.FindComponent(R3D_SideMuzzleComponent));
		if (!m_Effects)
			return false;
		BaseWeaponManagerComponent manager = m_Control.GetWeaponManager();
		if (!manager)
			return false;
		BaseWeaponComponent weapon = manager.GetCurrentWeapon();
		if (!weapon)
			return false;
		m_Gun = weapon.GetOwner();
		m_Muzzle = weapon.GetCurrentMuzzle();
		if (!m_Muzzle)
			return false;
		m_iAmmo = m_Muzzle.GetAmmoCount();
		m_Resource = Resource.Load(m_Config.m_sProjectile);
		if (m_Config.m_fSpin > 0 || m_Config.m_fStroke > 0)
			FindBone();
		return true;
	}

	bool Occupied()
	{
		BaseCompartmentSlot seat = m_Control.GetCompartmentSlot();
		return seat && seat.GetOccupant();
	}

	protected void FindBone()
	{
		Animation anim = m_Part.GetAnimation();
		if (!anim)
			return;
		string name = "v_recoil";
		if (m_Config.m_fSpin > 0)
			name = "v_barrel_spin";
		m_iBone = anim.GetBoneIndex(name);
		vector rest[4];
		if (m_iBone == -1 || !anim.GetBoneMatrix(m_iBone, rest))
			return;
		// The bore is model +Z at rest. SetBoneMatrix takes a bone-local delta.
		m_vAxis = Vector(rest[0][2], rest[1][2], rest[2][2]).Normalized();
	}

	void Animate(float dt)
	{
		if (m_iBone == -1 || !m_Part || !m_Part.GetAnimation())
			return;
		m_fAge += dt;
		vector delta[4];
		Math3D.MatrixIdentity4(delta);
		if (m_Config.m_fSpin > 0)
		{
			float wanted;
			if (m_fAge < 0.15)
				wanted = m_Config.m_fSpin;
			m_fSpin += (wanted - m_fSpin) * Math.Min(1, dt * 8);
			m_fTurn += m_fSpin * dt * Math.DEG2RAD;
			if (m_fTurn > Math.PI2)
				m_fTurn -= Math.PI2;
			float c = Math.Cos(m_fTurn);
			float s = Math.Sin(m_fTurn);
			for (int i = 0; i < 3; i++)
			{
				vector v = delta[i];
				delta[i] = v * c + (m_vAxis * v) * s + m_vAxis * (vector.Dot(m_vAxis, v) * (1 - c));
			}
		}
		else
		{
			float t;
			if (m_fAge < m_Config.m_fBack)
				t = m_fAge / m_Config.m_fBack;
			else if (m_Config.m_fReturn > 0)
				t = Math.Max(0, 1 - (m_fAge - m_Config.m_fBack) / m_Config.m_fReturn);
			delta[3] = m_vAxis * (-m_Config.m_fStroke * t);
		}
		m_Part.GetAnimation().SetBoneMatrix(m_Part, m_iBone, delta);
	}

	void Apply(vector angles)
	{
		m_vAngles = angles;
		// The turret.pap pitch bone has its local X axis reversed relative to the slot.
		angles[1] = -angles[1];
		m_Control.SetAimingAngles(angles[0] * Math.DEG2RAD, angles[1] * Math.DEG2RAD);
		m_Turret.SetAimingRotationWanted(angles * Math.DEG2RAD);
		m_Turret.SetAimingRotation(angles * Math.DEG2RAD);
	}

	bool Point(vector direction, float dt)
	{
		vector d = m_Part.VectorToLocal(direction.Normalized());
		vector desired = Vector(Math.Atan2(d[0], d[2]), Math.Asin(Math.Clamp(d[1], -1, 1)), 0) * Math.RAD2DEG;
		vector clamped = Vector(Math.Clamp(desired[0], m_vYaw[0], m_vYaw[1]), Math.Clamp(desired[1], m_vPitch[0], m_vPitch[1]), 0);
		m_iTurn = 0;
		if (desired[0] < m_vYaw[0])
			m_iTurn = -1;
		else if (desired[0] > m_vYaw[1])
			m_iTurn = 1;
		m_iStatus = 1;
		if (vector.DistanceSq(desired, clamped) >= 0.00001)
			m_iStatus = 3;
		vector step = clamped - m_vAngles;
		float maxStep = m_Config.m_fSlew * dt;
		if (step.Length() > maxStep)
			step = step.Normalized() * maxStep;
		Apply(m_vAngles + step);
		return vector.DistanceSq(desired, clamped) < 0.00001 && vector.DistanceSq(desired, m_vAngles) < 0.0025;
	}

	//! Check the live barrel, including the lag while the procedural animation
	//! catches up. Test the whole path out of the aircraft before advancing the spawn.
	bool ClearBore(IEntity owner)
	{
		if (vector.Dot(m_Gun.GetTransformAxis(2), m_vDirection) < 0.99985)
			return false;
		vector low, high;
		owner.GetBounds(low, high);
		TraceParam trace = new TraceParam();
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		trace.LayerMask = EPhysicsLayerPresets.Projectile;
		trace.Start = m_Gun.GetOrigin() + m_vDirection * 0.05;
		trace.End = trace.Start + m_vDirection * vector.Distance(low, high);
		return owner.GetWorld().TraceMove(trace, null) >= 1;
	}

	//! Iteratively lead in world space. The velocity inherited at launch includes the turn.
	//! Flight time includes the projectile's quadratic drag. Integrate only to the target
	//! distance, then correct for the measured residual in the rotating ground frame.
	bool Solve(Physics physics, vector aim, vector motion, float dt, bool corrected = true)
	{
		// A handover at the same scene keeps a recent calibration. An unlocked
		// sight never uses or modifies it, even briefly while a lock is requested.
		if (m_bHandover && corrected)
		{
			m_vTrim = m_Observer.RecentTrim(aim, m_Config.m_fMaxRange * 0.01);
			m_bHandover = false;
		}
		m_vAim = aim;
		vector p = m_Gun.GetOrigin() + m_Gun.GetTransformAxis(2) * m_Effects.m_fClearance;
		vector offset = aim - p;
		float distance = offset.Length();
		float speed = m_Config.m_fSpeed;
		if (distance < 1 || speed <= 0)
			return false;
		vector along = offset;
		along[1] = 0;
		along.Normalize();
		vector right = Vector(along[2], 0, -along[0]);
		vector correction;
		if (corrected)
			correction = along * m_vTrim[0] + right * m_vTrim[1];
		vector inherited = physics.GetVelocityAt(p);
		float time = distance / speed;
		vector velocity;
		for (int step = 0; step < 4; step++)
		{
			m_vIntercept = aim + motion * time;
			vector path = m_vIntercept - p + correction;
			path[1] = path[1] + 4.905 * time * time;
			// Effective time before drag. Solve |path / u - inherited| = speed.
			float k = speed * speed - inherited.LengthSq();
			if (k <= 0)
				return false;
			float b = vector.Dot(path, inherited);
			float u = (Math.Sqrt(b * b + k * path.LengthSq()) - b) / k;
			if (u < 0.001)
				return false;
			velocity = path / u - inherited;
			float x = m_Config.m_fDrag * path.Length();
			time = u * (1 + x * (0.5 + x * (0.166667 + x * 0.041667)));
		}
		m_vDirection = velocity.Normalized();
		bool ready = Point(m_vDirection, dt);
		m_fFlight = time;
		if (distance < m_Config.m_fMinRange || distance > m_Config.m_fMaxRange)
		{
			m_iStatus = 4;
			return false;
		}
		if (ready)
			m_iStatus = 2;
		return ready;
	}

	//! Unoccupied turrets aim but do not consume the native trigger. Only the
	//! server spends the current magazine. When occupied the station belongs
	//! to the player and the AI leaves its weapon and controls alone.
	bool Available()
	{
		if (Occupied())
			return false;
		BaseWeaponManagerComponent manager = m_Control.GetWeaponManager();
		if (!manager || !manager.GetCurrentWeapon() || manager.GetCurrentWeapon().GetOwner() != m_Gun)
			return false;
		BaseMagazineComponent mag = m_Muzzle.GetMagazine();
		if (!mag || !m_Resource || !m_Resource.IsValid())
			return false;
		m_iAmmo = mag.GetAmmoCount();
		return m_iAmmo > 0 && m_Config.m_iBurst > 0;
	}

	//! Rounds left now: an ammo truck fills the magazine without the mount knowing
	int Rounds()
	{
		if (m_Muzzle && m_Muzzle.GetMagazine())
			m_iAmmo = m_Muzzle.GetMagazine().GetAmmoCount();
		return m_iAmmo;
	}

	void Spent()
	{
		m_iAmmo--;
		m_Muzzle.GetMagazine().SetAmmoCount(m_iAmmo);
		m_iShots++;
		m_iBurst++;
		m_fAge = 0;
		m_fWait = m_Config.m_fInterval;
		if (m_iBurst >= m_Config.m_iBurst)
		{
			m_fWait = Math.Max(m_fWait, m_Config.m_fPause);
			m_iBurst = 0;
		}
	}

	IEntity Launch(IEntity aircraft, vector p, vector direction, vector velocity)
	{
		if (!m_Resource || !m_Resource.IsValid())
			return null;
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		Math3D.MatrixFromForwardVec(direction, sp.Transform);
		sp.Transform[3] = p;
		IEntity projectile;
		if (Replication.IsServer())
			projectile = GetGame().SpawnEntityPrefab(m_Resource, aircraft.GetWorld(), sp);
		else
			projectile = GetGame().SpawnEntityPrefabLocal(m_Resource, aircraft.GetWorld(), sp);
		if (!projectile)
			return null;
		ProjectileMoveComponent move = ProjectileMoveComponent.Cast(projectile.FindComponent(ProjectileMoveComponent));
		if (!move)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(projectile);
			return null;
		}
		IEntity pilot;
		Vehicle vehicle = Vehicle.Cast(aircraft);
		if (vehicle)
			pilot = vehicle.GetPilot();
		// Use the aircraft root as parent so the shell ignores the whole assembly.
		move.Launch(direction, velocity, 1, projectile, pilot, aircraft, null, null);
		if (!System.IsConsoleApp())
		{
			ParticleEffectEntitySpawnParams flash = new ParticleEffectEntitySpawnParams();
			// Ride along with the muzzle: at flying speed a flash left in the world falls behind at once.
			flash.TransformMode = ETransformMode.LOCAL;
			Math3D.MatrixIdentity4(flash.Transform);
			flash.Parent = m_Gun;
			flash.UseFrameEvent = true;
			if (!m_Effects.m_sFlash.IsEmpty())
				ParticleEffectEntity.SpawnParticleEffect(m_Effects.m_sFlash, flash);
			WeaponSoundComponent sound = WeaponSoundComponent.Cast(m_Gun.FindComponent(WeaponSoundComponent));
			if (sound && !m_Effects.m_sSound.IsEmpty())
				sound.SoundEvent(m_Effects.m_sSound);
		}
		return projectile;
	}
}
