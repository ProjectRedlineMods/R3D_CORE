void R3D_OnStoreLaunched(IEntity vehicle, IEntity projectile, IEntity store);
typedef func R3D_OnStoreLaunched;

//------------------------------------------------------------------------------------------------
//! Releases the stores (rocket pods, bomb racks) of an aircraft's weapons rack for its selected weapon group.
//! The game's own weapon-group firing does nothing under the car-based airplane controller, so for each shot
//! the server empties one loaded barrel of a store and spawns and launches that barrel's projectile.
//! Only stores whose rounds sit in their barrels (RocketEjectorMuzzleComponent, MuzzleInMagComponent) are
//! handled here: guns keep firing through the turret as before, so nothing fires twice.
//! The group's fire mode is honoured: SALVO fires every station once, RIPPLE fires the ripple quantity
//! across the stations at the ripple interval, SEQUENTIAL fires the next station.
class R3D_StoresFire
{
	static const float SPAWN_CLEARANCE = 0.3;	// m ahead of the store's front where a released round starts
	static const float IN_TUBE_LEAD = 0.06;		// s of the aircraft's forward travel added to that, for the in-tube frames

	//! Invoked on the server for every released round: (vehicle, projectile entity, store entity)
	static ref ScriptInvokerBase<R3D_OnStoreLaunched> s_OnStoreLaunched = new ScriptInvokerBase<R3D_OnStoreLaunched>();

	protected IEntity m_Vehicle;
	protected ADM_AirplaneInput m_Input;
	protected int m_iNextStation;

	//------------------------------------------------------------------------------------------------
	void R3D_StoresFire(IEntity vehicle, ADM_AirplaneInput input)
	{
		m_Vehicle = vehicle;
		m_Input = input;
	}

	//------------------------------------------------------------------------------------------------
	//! The weapons rack the pilot fires: the first child turret with a fire-mode manager, preferring the one
	//! the pilot compartment took over
	static TurretControllerComponent FindRack(IEntity vehicle, out SCR_FireModeManagerComponent fireModes)
	{
		TurretControllerComponent fallback;
		SCR_FireModeManagerComponent fallbackModes;
		IEntity child = vehicle.GetChildren();
		while (child)
		{
			TurretControllerComponent turret = TurretControllerComponent.Cast(child.FindComponent(TurretControllerComponent));
			SCR_FireModeManagerComponent modes = SCR_FireModeManagerComponent.Cast(child.FindComponent(SCR_FireModeManagerComponent));
			if (turret && modes)
			{
				if (turret.GetIsOverridden())
				{
					fireModes = modes;
					return turret;
				}
				if (!fallback)
				{
					fallback = turret;
					fallbackModes = modes;
				}
			}
			child = child.GetSibling();
		}
		fireModes = fallbackModes;
		return fallback;
	}

	//------------------------------------------------------------------------------------------------
	//! Store muzzles of the rack's selected weapon group. Weapon group ids index the rack's weapon slots as
	//! the weapon manager lists them (sorted by component ID, not by WeaponSlotIndex), the same way the game
	//! picks the group's weapon.
	static int GetGroupStores(TurretControllerComponent rack, SCR_FireModeManagerComponent fireModes, notnull array<BaseMuzzleComponent> stores)
	{
		stores.Clear();
		BaseWeaponManagerComponent weapons = rack.GetWeaponManager();
		if (!weapons)
			return 0;

		array<WeaponSlotComponent> slots = {};
		weapons.GetWeaponsSlots(slots);
		array<int> ids = {};
		fireModes.GetCurrentWeaponIndices(ids);
		foreach (int id : ids)
		{
			if (!slots.IsIndexValid(id) || !slots[id].GetWeaponEntity())
				continue;

			BaseWeaponComponent weapon = BaseWeaponComponent.Cast(slots[id].GetWeaponEntity().FindComponent(BaseWeaponComponent));
			if (!weapon)
				continue;

			BaseMuzzleComponent muzzle = weapon.GetCurrentMuzzle();
			if (RocketEjectorMuzzleComponent.Cast(muzzle) || MuzzleInMagComponent.Cast(muzzle))
				stores.Insert(muzzle);
		}
		return stores.Count();
	}

	//------------------------------------------------------------------------------------------------
	//! True when the rack's selected group holds stores this class fires
	static bool HasGroupStores(IEntity vehicle)
	{
		SCR_FireModeManagerComponent fireModes;
		TurretControllerComponent rack = FindRack(vehicle, fireModes);
		array<BaseMuzzleComponent> stores = {};
		return rack && fireModes && GetGroupStores(rack, fireModes, stores) > 0;
	}

	//------------------------------------------------------------------------------------------------
	//! Time between ripple shots, in ms. The cockpit ripple-interval knob (SCR_RippleFireIntervalAction) keeps its value
	//! in a signal on every machine, while the fire mode manager's own interval is fixed; the knob wins once it is set.
	static float GetRippleIntervalMs(IEntity rack, SCR_FireModeManagerComponent fireModes)
	{
		float interval = fireModes.GetRippleInterval();
		ActionsManagerComponent actions = ActionsManagerComponent.Cast(rack.FindComponent(ActionsManagerComponent));
		if (!actions)
			return interval;
		array<BaseUserAction> list = {};
		actions.GetActionsList(list);
		foreach (BaseUserAction action : list)
		{
			SCR_RippleFireIntervalAction knob = SCR_RippleFireIntervalAction.Cast(action);
			if (knob && knob.GetCurrentValue() > 0)
				return knob.GetCurrentValue();
		}
		return interval;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: release the selected group's stores for one press of the fire button
	void Fire()
	{
		if (!Replication.IsServer())
			return;
		SCR_FireModeManagerComponent fireModes;
		TurretControllerComponent rack = FindRack(m_Vehicle, fireModes);
		if (!rack || !fireModes)
			return;

		array<BaseMuzzleComponent> stores = {};
		if (GetGroupStores(rack, fireModes, stores) == 0)
			return;

		IEntity gunner = GetPilot();
		EWeaponGroupFireMode mode = fireModes.GetFireMode();
		int shots = 1;
		float interval = GetRippleIntervalMs(rack.GetOwner(), fireModes);
		if (mode == EWeaponGroupFireMode.SALVO)
		{
			shots = stores.Count();
			interval = 0;
			m_iNextStation = 0;
		}
		else if (mode == EWeaponGroupFireMode.RIPPLE)
		{
			shots = Math.Max(fireModes.GetRippleQuantity(), 1);
		}

		for (int i = 0; i < shots; i++)
		{
			BaseMuzzleComponent muzzle;
			if (mode == EWeaponGroupFireMode.SALVO)
			{
				// every station once: an empty station is skipped, not replaced by a second round from another
				muzzle = stores[i];
				if (FreeRounds(muzzle) <= 0)
					continue;
			}
			else
			{
				muzzle = NextLoadedStore(stores);
				if (!muzzle)
					break;	// group is empty
			}

			// The ammo count only drops when the queued shot runs, so the round is booked now: otherwise every shot
			// of this press (and of a ripple still running) is planned against the same unchanged counts
			Book(muzzle);

			// Every round launches from the call queue, outside the frame update that read the fire input
			GetGame().GetCallqueue().CallLater(FireOne, interval * i, false, muzzle, gunner, m_iPress, gunner != null);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server: what is still queued from the presses so far stays aboard (an attack run called off)
	void CancelQueued()
	{
		m_iPress++;
		// their rounds are free again at once: the next press must not find the group empty until the old calls have run
		m_mBooked.Clear();
		m_iBookedTotal = 0;
	}
	protected int m_iPress;

	//------------------------------------------------------------------------------------------------
	// Rounds of each station already given to a queued shot that has not run yet
	protected ref map<BaseMuzzleComponent, int> m_mBooked = new map<BaseMuzzleComponent, int>();
	protected int m_iBookedTotal;

	//------------------------------------------------------------------------------------------------
	//! Loaded rounds of the station that no queued shot has taken yet
	protected int FreeRounds(BaseMuzzleComponent muzzle)
	{
		if (!muzzle)
			return 0;

		int booked;
		m_mBooked.Find(muzzle, booked);
		return muzzle.GetAmmoCount() - booked;
	}

	//------------------------------------------------------------------------------------------------
	protected void Book(BaseMuzzleComponent muzzle)
	{
		int booked;
		m_mBooked.Find(muzzle, booked);
		m_mBooked.Set(muzzle, booked + 1);
		m_iBookedTotal++;
	}

	//------------------------------------------------------------------------------------------------
	//! A queued shot runs (or finds its store gone): its round is no longer booked
	protected void Unbook(BaseMuzzleComponent muzzle)
	{
		m_iBookedTotal--;
		if (m_iBookedTotal <= 0)
		{
			// nothing queued: also drops entries of stores deleted meanwhile
			m_iBookedTotal = 0;
			m_mBooked.Clear();
			return;
		}

		int booked;
		if (muzzle && m_mBooked.Find(muzzle, booked) && booked > 0)
			m_mBooked.Set(muzzle, booked - 1);
	}

	//------------------------------------------------------------------------------------------------
	//! Next station, round robin, that still has a loaded barrel no queued shot has taken
	protected BaseMuzzleComponent NextLoadedStore(array<BaseMuzzleComponent> stores)
	{
		int count = stores.Count();
		for (int tried = 0; tried < count; tried++)
		{
			BaseMuzzleComponent muzzle = stores[m_iNextStation % count];
			m_iNextStation = (m_iNextStation + 1) % count;
			if (FreeRounds(muzzle) > 0)
				return muzzle;
		}
		return null;
	}

	//------------------------------------------------------------------------------------------------
	//! The character the released rounds are credited to: the occupant of the pilot seat the vehicle controller
	//! is flown from, else of any occupied pilot seat (the first pilot slot in the list can be an empty one)
	protected IEntity GetPilot()
	{
		Vehicle vehicle = Vehicle.Cast(m_Vehicle);
		if (vehicle)
		{
			IEntity pilot = vehicle.GetPilot();
			if (pilot)
				return pilot;
		}

		BaseCompartmentManagerComponent compartments = BaseCompartmentManagerComponent.Cast(m_Vehicle.FindComponent(BaseCompartmentManagerComponent));
		if (!compartments)
			return null;

		array<BaseCompartmentSlot> slots = {};
		compartments.GetCompartments(slots);
		foreach (BaseCompartmentSlot slot : slots)
		{
			if (PilotCompartmentSlot.Cast(slot) && slot.GetOccupant())
				return slot.GetOccupant();
		}
		return null;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: empty one loaded barrel of the store and launch its projectile
	protected void FireOne(BaseMuzzleComponent muzzle, IEntity gunner, int press, bool byPilot)
	{
		if (press != m_iPress)
			return;	// called off: CancelQueued has given its round back
		Unbook(muzzle);
		if (!muzzle || !m_Vehicle)
			return;
		// the rest of a ripple stays aboard when whoever asked for it has left the controls, died or passed out
		if (byPilot && (!gunner || GetPilot() != gunner || !R3D_CrewAccess.IsFit(gunner)))
			return;

		// A ripple still queued when the aircraft is destroyed stops there: the wreck is still this entity and
		// still carries its stores
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.Cast(m_Vehicle.FindComponent(SCR_DamageManagerComponent));
		if (damage && damage.IsDestroyed())
			return;

		IEntity store = muzzle.GetOwner();
		vector transform[4];
		store.GetWorldTransform(transform);
		vector direction = transform[2];

		// Rocket pods and bomb racks hold each round as an entity in its barrel; other stores only count rounds
		RocketEjectorMuzzleComponent ejector = RocketEjectorMuzzleComponent.Cast(muzzle);
		ResourceName prefab;
		int barrel = -1;
		for (int b = 0, n = muzzle.GetBarrelsCount(); b < n; b++)
		{
			if (ejector)
			{
				IEntity loaded = ejector.GetBarrelProjectile(b);
				if (!loaded || !loaded.GetPrefabData())
					continue;

				prefab = loaded.GetPrefabData().GetPrefabName();
				transform[3] = loaded.GetOrigin();	// launch from that barrel
			}
			else
			{
				if (!muzzle.IsBarrelChambered(b))
					continue;

				prefab = muzzle.GetDefaultMagazineOrProjectileName();
			}
			barrel = b;
			break;
		}
		if (barrel < 0)
			return;

		vector velocity;
		Physics physics = m_Vehicle.GetPhysics();
		if (physics)
			velocity = physics.GetVelocity();

		// The round starts ahead of the store, clear of its collider. In its first frames ("in the tube") a missile
		// moves at its raw launch speed only, so it also gets the distance the aircraft covers meanwhile: otherwise
		// the pod and the rounds still loaded in it catch up with it and it ricochets off as a dud and climbs away.
		vector mins, maxs;
		store.GetBounds(mins, maxs);
		vector local = store.CoordToLocal(transform[3]);
		local[2] = Math.Max(local[2], maxs[2] + SPAWN_CLEARANCE + Math.Max(vector.Dot(velocity, direction), 0) * IN_TUBE_LEAD);
		transform[3] = store.CoordToParent(local);

		Resource resource = Resource.Load(prefab);
		if (!resource || !resource.IsValid())
			return;

		// Empty the barrel first so the launched round doesn't collide with the one it replaces
		if (ejector)
			ejector.UnloadBarrel(barrel);
		else
			muzzle.ClearChamber(barrel);

		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;
		params.Transform = transform;
		IEntity projectile = GetGame().SpawnEntityPrefab(resource, store.GetWorld(), params);
		if (!projectile)
			return;

		Launch(projectile, direction, velocity, gunner, store);
		if (m_Input)
			m_Input.OnStoreLaunched(projectile, direction, velocity, store);
		s_OnStoreLaunched.Invoke(m_Vehicle, projectile, store);
	}

	//------------------------------------------------------------------------------------------------
	//! Launch a released round. The store is the projectile's parent entity, which its hit detection ignores:
	//! with the aircraft as parent instead, the pod (moving on at the aircraft's speed) catches the round in its
	//! first frames and it ricochets off as a dud.
	static void Launch(IEntity projectile, vector direction, vector velocity, IEntity gunner, IEntity store)
	{
		if (!projectile)
			return;

		ProjectileMoveComponent move = ProjectileMoveComponent.Cast(projectile.FindComponent(ProjectileMoveComponent));
		if (!move)
			return;

		// A missile (rockets, and the vanilla Mk82) does not keep the parent velocity: it flies at its own launch
		// speed, InitSpeed x speed factor, so from a jet the aircraft would overtake and hit its own rockets.
		// Scale the launch speed instead, so it leaves at the aircraft's speed along its axis plus its own.
		float speedCoef = 1;
		float initSpeed;
		vector parentVelocity = velocity;
		BaseContainer source = move.GetComponentSource(projectile);
		if (MissileMoveComponent.Cast(move) && source && source.Get("InitSpeed", initSpeed) && initSpeed > 0)
		{
			speedCoef = 1 + Math.Max(vector.Dot(velocity, direction), 0) / initSpeed;
			parentVelocity = vector.Zero;
		}

		// The weapon argument stays null: passing the store entity there crashes the game (1.9)
		move.Launch(direction, parentVelocity, speedCoef, projectile, gunner, store, null, null);

		// The launcher must remain the collision parent, but it can also get credited for an AI pilot's shot.
		// Only replace that fallback on the server. Client replays have no gunner.
		if (!gunner || !store)
			return;
		Instigator credit = move.GetInstigator();
		if (credit && credit.GetInstigatorType() == InstigatorType.INSTIGATOR_OTHER && credit.GetInstigatorEntity() == store)
		{
			Instigator pilot = Instigator.CreateInstigator(gunner);
			if (pilot && pilot.GetInstigatorType() == InstigatorType.INSTIGATOR_AI)
				move.SetInstigator(pilot);
		}
	}
}
