[ComponentEditorProps(category: "R3D/Aircraft", description: "Aircraft weight: adds supplies, fuel, loaded vehicles and people on board to the physics mass, and enforces the maximum payload")]
class R3D_AircraftMassComponentClass : ScriptComponentClass
{
}

//! Makes an aircraft as heavy as what it carries. The prefab's physics Mass is the empty weight; on top of it come
//!  - supplies in its resource store (kg per supply point, vanilla crates weigh about 1.25 kg per supply),
//!  - fuel in its fuel tanks (kg per litre),
//!  - vehicles attached to it (cargo slots), at their own physics mass,
//!  - people in its seats (kg each, with kit),
//!  - with m_bCountStores, the bombs and rockets loaded on its hardpoints (their own physics mass; they leave the
//!    hierarchy when released, so the weight drops as they go), and the racks, pods and guns that carry an
//!    R3D_StoreWeightComponent, with the ammunition of the guns,
//!  - extra payload a mission or a test sets.
//! Payload is everything but the fuel; it may not pass the maximum payload (loading checks CanCarry).
//!
//! Every machine works the weight out from state it already has replicated (supplies, fuel, attachments, seats), so the
//! physics on the owner and the prediction on the clients agree and nothing extra goes over the network. The mass only
//! changes when the load changes by more than a few kilograms, checked once a second.
//! Replaces R3D_DynamicMassComponent on aircraft: do not use both on one prefab.
class R3D_AircraftMassComponent : ScriptComponent
{
	[Attribute("1.25", UIWidgets.EditBox, "Weight of one supply point, kg (vanilla crates: 50 kg for 40 supplies)", category: "Weight")]
	protected float m_fKgPerSupply;

	[Attribute("0.8", UIWidgets.EditBox, "Fuel density, kg per litre (jet fuel 0.8)", category: "Weight")]
	protected float m_fKgPerLitre;

	[Attribute("100", UIWidgets.EditBox, "Weight of a person on board with kit, kg", category: "Weight")]
	protected float m_fKgPerPerson;

	[Attribute("0", UIWidgets.EditBox, "Maximum payload, kg: set your aircraft's own. 0 for no limit", category: "Weight")]
	protected float m_fMaxPayload;

	[Attribute("0", UIWidgets.CheckBox, "Count the stores loaded on the hardpoints (ejectable bombs and rockets, at their physics mass) as payload", category: "Weight")]
	protected bool m_bCountStores;

	[Attribute("0 0 0", UIWidgets.EditBox, "Resistance to turning (pitch, yaw, roll), kg m^2, at m_fInertiaMass: give the prefab's InertiaOverride values. It then grows and shrinks with the weight, so a loaded aircraft answers more slowly; the physics engine keeps it the same whatever the weight. 0 0 0: left alone", params: "inf inf 0 purpose=coords")]
	protected vector m_vInertia;

	[Attribute("0", UIWidgets.EditBox, "Weight the m_vInertia values are for, kg (0: left alone)")]
	protected float m_fInertiaMass;

	[Attribute("0", UIWidgets.EditBox, "Air drag of the loaded stores: drag area x drag coefficient (m^2) of a 1 kg one, growing with mass^(2/3) as a body's size does. 0.0006 gives 0.024 m^2 for 250 kg. 0: none. Needs the stores counted", category: "Weight")]
	protected float m_fStoreDrag;

	[Attribute("0", UIWidgets.CheckBox, "An uneven load on the hardpoints pulls the heavier wing down. Needs the stores counted", category: "Weight")]
	protected bool m_bStoreImbalance;

	[Attribute("0", UIWidgets.CheckBox, "Where the load sits moves the balance point: vehicles and pallets in the cargo slots, people in the seats and (counted) stores weigh at their own positions, and the flight model adds the moment of the shifted centre of mass (the physics engine's own stays where the prefab put it). With m_vInertia, their distance from the centre also adds to the resistance to turning. Supplies, fuel and extra payload sit at m_vSupplyStation and m_vFuelStation, else at the centre. Replaces m_bStoreImbalance", category: "Weight")]
	protected bool m_bLoadBalance;

	[Attribute("0 0 0", UIWidgets.EditBox, "With m_bLoadBalance: where the supplies and the extra payload sit, model coordinates (m). 0 0 0: at the centre of mass", category: "Weight")]
	protected vector m_vSupplyStation;

	[Attribute("0 0 0", UIWidgets.EditBox, "With m_bLoadBalance: where the fuel sits, model coordinates (m). 0 0 0: at the centre of mass", category: "Weight")]
	protected vector m_vFuelStation;

	[Attribute("0", UIWidgets.CheckBox, "With m_bLoadBalance and no m_vFuelStation: the fuel weighs at the main wing's area centre (from the flight model's wing sections: the wing and centre tanks), so the balance moves as it burns", category: "Weight")]
	protected bool m_bFuelAtWing;

	[Attribute("1", UIWidgets.EditBox, "How often the weight is worked out, seconds", category: "Weight")]
	protected float m_fInterval;

	protected bool m_bEmptyKnown;
	protected SCR_ResourceComponent m_Resources;
	protected FuelManagerComponent m_Fuel;
	protected BaseCompartmentManagerComponent m_Compartments;
	protected float m_fEmptyMass;
	[RplProp(onRplName: "OnExtraPayloadRpl")]
	protected float m_fExtraPayload;	// replicated from the authority, so every machine weighs it alike
	protected float m_fNextUpdate;

	// last result
	protected float m_fSupplyKg;
	protected float m_fFuelKg;
	protected float m_fCargoKg;
	protected float m_fPeopleKg;
	protected float m_fStoresKg;
	protected float m_fStoresSide;		// kg x metres right of the centreline
	protected float m_fInertiaSetFor;	// kg
	protected float m_fStoresDragArea;	// m^2
	protected float m_fStoresDragSide;	// m^2 x metres right of the centreline
	protected vector m_vLoadMoment;		// m_bLoadBalance: kg x model-frame offset from the physics centre of mass, of what weighs at its own place
	protected vector m_vLoadSquares;	// the same loads: kg x offset^2 per axis (x^2, y^2, z^2)
	protected float m_fPointKg;			// their weight
	protected vector m_vBalanceOffset;	// m_vLoadMoment / total mass: where the real centre of mass sits, model frame
	protected vector m_vInertiaMoment;	// m_vLoadMoment the inertia was last set for
	protected vector m_vInertiaSquares;	// and m_vLoadSquares

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		Physics ph = owner.GetPhysics();
		if (ph)
		{
			m_fEmptyMass = ph.GetMass();
			m_bEmptyKnown = true;
		}
		m_Resources = SCR_ResourceComponent.Cast(owner.FindComponent(SCR_ResourceComponent));
		m_Fuel = FuelManagerComponent.Cast(owner.FindComponent(FuelManagerComponent));
		m_Compartments = BaseCompartmentManagerComponent.Cast(owner.FindComponent(BaseCompartmentManagerComponent));
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		if (now < m_fNextUpdate)
			return;
		m_fNextUpdate = now + m_fInterval;
		UpdateMass();
	}

	//! A machine that does not simulate the aircraft gets no frames here: the weight is worked out when something there
	//! (a loadmaster's screen, a weight display) asks for it, at most once an interval
	protected void Refresh()
	{
		IEntity owner = GetOwner();
		if (!owner || !owner.GetWorld())
			return;
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		if (now < m_fNextUpdate + Math.Max(m_fInterval, 0.25))
			return;	// frames do come, or it was just done
		m_fNextUpdate = now;
		UpdateMass();
	}

	//------------------------------------------------------------------------------------------------
	//! Work the weight out now and give it to the physics
	void UpdateMass()
	{
		// the physics object is only ever held locally (Enfusion: Physics pointers are not kept in members)
		Physics ph = GetOwner().GetPhysics();
		if (!ph)
			return;
		if (!m_bEmptyKnown)
		{
			m_fEmptyMass = ph.GetMass();
			m_bEmptyKnown = true;
		}
		m_fSupplyKg = SupplyCount() * m_fKgPerSupply;
		m_fFuelKg = 0;
		if (m_Fuel)
			m_fFuelKg = m_Fuel.GetTotalFuel() * m_fKgPerLitre;
		m_fCargoKg = AttachedVehicleMass(GetOwner());
		m_fPeopleKg = PeopleOnBoard() * m_fKgPerPerson;
		m_fStoresKg = 0;
		m_fStoresSide = 0;
		m_fStoresDragArea = 0;
		m_fStoresDragSide = 0;
		if (m_bCountStores)
			m_fStoresKg = StoresMass(GetOwner());
		m_vLoadMoment = vector.Zero;
		m_vLoadSquares = vector.Zero;
		m_fPointKg = 0;
		if (m_bLoadBalance)
			WeighLoadPositions(ph);

		float mass = m_fEmptyMass + m_fFuelKg + m_fSupplyKg + m_fCargoKg + m_fPeopleKg + m_fStoresKg + m_fExtraPayload;
		if (Math.AbsFloat(ph.GetMass() - mass) > 5)
			ph.SetMass(mass);
		m_vBalanceOffset = vector.Zero;
		if (m_bLoadBalance && mass > 0)
			m_vBalanceOffset = m_vLoadMoment / mass;
		// moved: the balance by 1 cm or more, or the placed loads' spread by 1% of the turning resistance (fuel burning
		// off no longer resets the inertia every few seconds)
		float smallest = Math.Min(m_vInertia[0], Math.Min(m_vInertia[1], m_vInertia[2]));
		float spread = Math.Max(smallest * (mass / Math.Max(m_fInertiaMass, 1)) * 0.01, 200);
		bool moved = m_bLoadBalance && (vector.Distance(m_vLoadMoment, m_vInertiaMoment) > Math.Max(0.01 * mass, 50) || vector.Distance(m_vLoadSquares, m_vInertiaSquares) > spread);
		if (m_fInertiaMass > 0 && m_vInertia[0] > 0 && m_vInertia[1] > 0 && m_vInertia[2] > 0 && (Math.AbsFloat(mass - m_fInertiaSetFor) > 50 || moved))
		{
			m_fInertiaSetFor = mass;
			if (moved && R3D_TestSwitch.IsOn("r3dMassDebug"))
				Print("R3D_AircraftMassComponent: load moved, " + DebugState(), LogLevel.NORMAL);
			m_vInertiaMoment = m_vLoadMoment;
			m_vInertiaSquares = m_vLoadSquares;
			if (!m_bLoadBalance)
				ph.SetInertiaTensorV(m_vInertia * (mass / m_fInertiaMass));
			else
			{
				// the rest scaled as before, the placed loads by their distance from the centre (pitch about x: y^2 + z^2, ...)
				vector own = m_vInertia * (Math.Max(mass - m_fPointKg, 1) / m_fInertiaMass);
				// about the real centre: less the whole mass at the offset (parallel axis)
				vector d = m_vBalanceOffset;
				vector sq = m_vLoadSquares - Vector(d[0] * d[0], d[1] * d[1], d[2] * d[2]) * mass;
				vector placed = Vector(sq[1] + sq[2], sq[0] + sq[2], sq[0] + sq[1]);
				ph.SetInertiaTensorV(own + Vector(Math.Max(placed[0], 0), Math.Max(placed[1], 0), Math.Max(placed[2], 0)));
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Where the supplies weigh, m forward of the origin, as the flight model has it (unset: at the centre of mass)
	float GetSupplyStation()
	{
		if (m_vSupplyStation != vector.Zero)
			return m_vSupplyStation[2];
		Physics ph = GetOwner().GetPhysics();
		if (!ph)
			return 0;
		return ph.GetCenterOfMass()[2];
	}

	//------------------------------------------------------------------------------------------------
	//! m_bLoadBalance: the moment of the loads that weigh at their own places, about the physics centre of mass
	protected void WeighLoadPositions(Physics ph)
	{
		IEntity owner = GetOwner();
		vector com = ph.GetCenterOfMass();
		AddLoadPositions(owner, owner, com);
		// stations: the supplies and extra payload, the fuel (unset: they stay at the centre)
		if (m_vSupplyStation != vector.Zero)
			AddLoad(m_fSupplyKg + m_fExtraPayload, m_vSupplyStation - com);
		if (m_vFuelStation != vector.Zero)
			AddLoad(m_fFuelKg, m_vFuelStation - com);
		else if (m_bFuelAtWing)
		{
			ADM_FixedWingSimulation sim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
			// spread over the span: half at each side's root-mean-square distance out (keeps its share of the turning
			// resistance about the roll and yaw axes)
			vector wing;
			float spanX;
			if (sim && sim.GetMainWingCentre(wing, spanX))
			{
				vector side = Vector(spanX, 0, 0);
				AddLoad(m_fFuelKg * 0.5, wing + side - com);
				AddLoad(m_fFuelKg * 0.5, wing - side - com);
			}
		}
		if (m_Compartments && m_fKgPerPerson > 0)
		{
			array<BaseCompartmentSlot> slots = {};
			m_Compartments.GetCompartments(slots);
			foreach (BaseCompartmentSlot slot : slots)
			{
				if (slot && slot.GetOccupant())
					AddLoad(m_fKgPerPerson, owner.CoordToLocal(slot.GetOccupant().GetOrigin()) - com);
			}
		}
	}

	protected void AddLoad(float kg, vector r)
	{
		m_fPointKg += kg;
		m_vLoadMoment += r * kg;
		m_vLoadSquares += Vector(r[0] * r[0], r[1] * r[1], r[2] * r[2]) * kg;
	}

	//! Vehicles, pallets and (counted) stores below parent, at their places (the same things the weights above count)
	protected void AddLoadPositions(IEntity owner, IEntity parent, vector com)
	{
		IEntity child = parent.GetChildren();
		while (child)
		{
			if ((Vehicle.Cast(child) || child.FindComponent(R3D_LoadableCargoComponent)) && child.GetPhysics())
				AddLoad(child.GetPhysics().GetMass(), owner.CoordToLocal(BodyCentre(child)) - com);
			else if (m_bCountStores && EjectableProjectile.Cast(child))
			{
				if (child.GetPhysics())
					AddLoad(child.GetPhysics().GetMass(), owner.CoordToLocal(BodyCentre(child)) - com);
			}
			else
			{
				if (m_bCountStores)
				{
					R3D_StoreWeightComponent item = R3D_StoreWeightComponent.Cast(child.FindComponent(R3D_StoreWeightComponent));
					if (item)
						AddLoad(item.GetWeight(), owner.CoordToLocal(child.GetOrigin()) - com);
				}
				AddLoadPositions(owner, child, com);
			}
			child = child.GetSibling();
		}
	}

	//! A load's own centre of mass, world (its physics centre carried by its world transform)
	protected vector BodyCentre(IEntity e)
	{
		vector mat[4];
		e.GetWorldTransform(mat);
		return e.GetPhysics().GetCenterOfMass().Multiply4(mat);
	}

	//! m_bLoadBalance: where the real centre of mass sits relative to the physics one, model frame, metres
	vector GetBalanceOffset()
	{
		return m_vBalanceOffset;
	}

	//------------------------------------------------------------------------------------------------
	protected float SupplyCount()
	{
		if (!m_Resources)
			return 0;
		float stored, max;
		if (!SCR_ResourceSystemHelper.GetStoredAndMaxResources(m_Resources, stored, max))
			return 0;
		return Math.Max(stored, 0);
	}

	//------------------------------------------------------------------------------------------------
	//! Vehicles and loadable cargo (pallets) hanging in the hierarchy below the aircraft (cargo slots), not counting the
	//! vehicles inside them twice
	protected float AttachedVehicleMass(IEntity parent)
	{
		float total = 0;
		IEntity child = parent.GetChildren();
		while (child)
		{
			if ((Vehicle.Cast(child) || child.FindComponent(R3D_LoadableCargoComponent)) && child.GetPhysics())
				total += child.GetPhysics().GetMass();
			else
				total += AttachedVehicleMass(child);
			child = child.GetSibling();
		}
		return total;
	}

	//------------------------------------------------------------------------------------------------
	//! Bombs and rockets still loaded anywhere below the aircraft (on racks and in pods), plus the racks, pods and guns
	//! themselves: those have no physics mass, so they count only where an R3D_StoreWeightComponent gives their weight
	protected float StoresMass(IEntity parent)
	{
		float total = 0;
		IEntity child = parent.GetChildren();
		while (child)
		{
			if (EjectableProjectile.Cast(child))
			{
				if (child.GetPhysics())
				{
					float kg = child.GetPhysics().GetMass();
					float side = GetOwner().CoordToLocal(child.GetOrigin())[0];
					float area = m_fStoreDrag * Math.Pow(kg, 0.667);
					total += kg;
					m_fStoresSide += kg * side;
					m_fStoresDragArea += area;
					m_fStoresDragSide += area * side;
				}
			}
			// vehicles and loadable cargo are weighed whole by AttachedVehicleMass: do not count what they carry again
			else if (!Vehicle.Cast(child) && !child.FindComponent(R3D_LoadableCargoComponent))
			{
				R3D_StoreWeightComponent item = R3D_StoreWeightComponent.Cast(child.FindComponent(R3D_StoreWeightComponent));
				if (item)
				{
					float itemKg = item.GetWeight();
					total += itemKg;
					m_fStoresSide += itemKg * GetOwner().CoordToLocal(child.GetOrigin())[0];
				}
				total += StoresMass(child);
			}
			child = child.GetSibling();
		}
		return total;
	}

	//------------------------------------------------------------------------------------------------
	protected int PeopleOnBoard()
	{
		if (!m_Compartments)
			return 0;
		array<BaseCompartmentSlot> slots = {};
		m_Compartments.GetCompartments(slots);
		int count = 0;
		foreach (BaseCompartmentSlot slot : slots)
		{
			if (slot && slot.GetOccupant())
				count++;
		}
		return count;
	}

	//------------------------------------------------------------------------------------------------
	//! Extra payload in kg on top of what the aircraft counts itself (mission settings, supply flights, tests). Set on
	//! the authority it is replicated to every machine; set on a client it weighs only there until the authority's
	//! value arrives.
	void SetExtraPayload(float kg)
	{
		m_fExtraPayload = Math.Max(kg, 0);
		UpdateMass();
		RplComponent rpl = RplComponent.Cast(GetOwner().FindComponent(RplComponent));
		if (!rpl || !rpl.IsProxy())
			Replication.BumpMe();
	}

	protected void OnExtraPayloadRpl()
	{
		UpdateMass();
	}

	//------------------------------------------------------------------------------------------------
	float GetEmptyMass()
	{
		Refresh();
		return m_fEmptyMass;
	}

	//! Everything carried except the fuel, kg
	float GetPayload()
	{
		Refresh();
		return m_fSupplyKg + m_fCargoKg + m_fPeopleKg + m_fStoresKg + m_fExtraPayload;
	}

	//! Vehicles and pallets in the cargo slots, kg (part of the payload)
	float GetCargoMass()
	{
		Refresh();
		return m_fCargoKg;
	}

	//! Bombs and rockets on the hardpoints, kg (part of the payload; 0 unless m_bCountStores)
	float GetStoresMass()
	{
		Refresh();
		return m_fStoresKg;
	}

	//! Drag area x coefficient of the stores, m^2, and how far right of the centreline it acts, metres
	float GetStoresDrag(out float side)
	{
		side = 0;
		if (m_fStoresDragArea > 0)
			side = m_fStoresDragSide / m_fStoresDragArea;
		return m_fStoresDragArea;
	}

	//! Uneven load, kg x metres right of the centreline (0 unless m_bStoreImbalance)
	float GetStoresImbalance()
	{
		if (!m_bStoreImbalance || m_bLoadBalance)
			return 0;
		return m_fStoresSide;
	}

	float GetFuelMass()
	{
		Refresh();
		return m_fFuelKg;
	}

	float GetTotalMass()
	{
		float payload = GetPayload();	// first: it may work out the fuel anew too
		return m_fEmptyMass + m_fFuelKg + payload;
	}

	float GetMaxPayload()
	{
		return m_fMaxPayload;
	}

	float GetKgPerSupply()
	{
		return m_fKgPerSupply;
	}

	//! May this much more be loaded without passing the maximum payload?
	bool CanCarry(float kg)
	{
		if (m_fMaxPayload <= 0)
			return true;
		UpdateMass();
		return GetPayload() + kg <= m_fMaxPayload;
	}

	//! How many more supplies fit within the maximum payload (-1: no limit)
	float GetSupplyRoom()
	{
		if (m_fMaxPayload <= 0 || m_fKgPerSupply <= 0)
			return -1;
		return Math.Max(m_fMaxPayload - GetPayload(), 0) / m_fKgPerSupply;
	}

	//------------------------------------------------------------------------------------------------
	string DebugState()
	{
		return string.Format("mass %1 kg = empty %2 + fuel %3 + payload %4 (supplies %5, vehicles %6, people %7, stores %8, extra %9)",
			Math.Round(GetTotalMass()), Math.Round(m_fEmptyMass), Math.Round(m_fFuelKg), Math.Round(GetPayload()),
			Math.Round(m_fSupplyKg), Math.Round(m_fCargoKg), Math.Round(m_fPeopleKg), Math.Round(m_fStoresKg), Math.Round(m_fExtraPayload)) + " of max payload " + Math.Round(m_fMaxPayload) + string.Format(", balance offset %1 m from %2 kg placed", m_vBalanceOffset, Math.Round(m_fPointKg));
	}
}
