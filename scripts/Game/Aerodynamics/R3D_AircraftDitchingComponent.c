[ComponentEditorProps(category: "R3D/Aircraft", description: "Ditching: an aircraft that comes down in the sea floods its engines, sinks, and is lost with everyone still inside")]
class R3D_AircraftDitchingComponentClass : ScriptComponentClass
{
}

//! What happens when an aircraft comes down in the sea.
//!  - Ditched: once the water reaches m_fFloodDepth above the aircraft's origin (its lowest point on the wheels), every
//!    ADM engine floods and stops for good, and the autopilot lets go.
//!  - Sinking: the aircraft is pushed down (m_fSinkWeight of its weight) so it does not float about.
//!  - Lost: once the water is m_fSubmergedDepth above the origin (the cabin is full), or m_fMaxFloatTime after ditching,
//!    the aircraft is destroyed, and everyone still inside dies: people in its seats and people standing in its hold.
//!    Who got out in time swims (vanilla drowning takes over from there).
//! Damage is dealt on the authority (it replicates); the sinking push runs where the physics is simulated. Only the sea
//! counts (lakes and rivers have no height query).
class R3D_AircraftDitchingComponent : ScriptComponent
{
	[Attribute("1.5", UIWidgets.EditBox, "Water this far above the origin (m) floods the engines: the aircraft has ditched")]
	protected float m_fFloodDepth;

	[Attribute("4", UIWidgets.EditBox, "Water this far above the origin (m) fills the cabin: the aircraft and everyone inside are lost")]
	protected float m_fSubmergedDepth;

	[Attribute("90", UIWidgets.EditBox, "Lost at the latest this long after ditching, seconds")]
	protected float m_fMaxFloatTime;

	[Attribute("0.3", UIWidgets.EditBox, "Downward push while ditched, as a share of the aircraft's weight")]
	protected float m_fSinkWeight;

	[Attribute("2.5", UIWidgets.EditBox, "Half width of the cabin, metres to either side of the centreline: people further out (under a wing) are outside")]
	protected float m_fCabinHalfWidth;

	[Attribute("60", UIWidgets.EditBox, "After the aircraft is lost, keep drowning anyone in the wreck this long, seconds")]
	protected float m_fWreckCheckTime;

	[Attribute("0.25", UIWidgets.EditBox, "How often the water is checked, seconds")]
	protected float m_fInterval;

	protected RplComponent m_Rpl;
	protected SCR_DamageManagerComponent m_Damage;
	protected BaseCompartmentManagerComponent m_Compartments;
	protected float m_fNextCheck;
	protected float m_fDepth;			// water above the origin, m (negative: above the water)
	[RplProp()]
	protected bool m_bDitched;		// replicated: the sinking push runs where the physics is, which may be a client
	protected float m_fDitchedAt;
	protected bool m_bLost;
	protected float m_fLostAt;
	protected ref array<IEntity> m_aFound = {};

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));
		m_Damage = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));
		m_Compartments = BaseCompartmentManagerComponent.Cast(owner.FindComponent(BaseCompartmentManagerComponent));
		SetEventMask(owner, EntityEvent.FRAME | EntityEvent.SIMULATE);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		BaseWorld world = owner.GetWorld();
		float now = world.GetWorldTime() / 1000.0;
		if (now < m_fNextCheck)
			return;
		m_fNextCheck = now + m_fInterval;

		if (!world.IsOcean())
			return;
		vector pos = owner.GetOrigin();
		m_fDepth = world.GetOceanHeight(pos[0], pos[2]) - pos[1];

		bool authority = !m_Rpl || !m_Rpl.IsProxy();
		if (!authority)
			return;

		if (!m_bDitched && m_fDepth > m_fFloodDepth)
			Ditch(owner, now);
		if (!m_bDitched)
			return;

		if (!m_bLost && (m_fDepth > m_fSubmergedDepth || now - m_fDitchedAt > m_fMaxFloatTime))
			Lose(owner);
		if (m_bLost && now - m_fLostAt < m_fWreckCheckTime)
			KillThoseInside(owner);	// also anyone who climbs into the wreck afterwards
	}

	//------------------------------------------------------------------------------------------------
	//! Push the ditched aircraft under (where its physics runs)
	override void EOnSimulate(IEntity owner, float timeSlice)
	{
		if (m_fDepth <= 0 || !IsDitched())
			return;
		if (m_Rpl && !m_Rpl.IsOwner())
			return;
		Physics ph = owner.GetPhysics();
		if (!ph || !ph.IsDynamic())
			return;
		ph.ApplyImpulse(Physics.VGravity * ph.GetMass() * m_fSinkWeight * timeSlice);
	}

	//------------------------------------------------------------------------------------------------
	//! Authority: engines flood, the autopilot lets go
	protected void Ditch(IEntity owner, float now)
	{
		m_bDitched = true;
		m_fDitchedAt = now;
		Replication.BumpMe();

		array<Managed> engines = {};
		owner.FindComponents(ADM_EngineComponent, engines);
		foreach (Managed m : engines)
		{
			ADM_EngineComponent engine = ADM_EngineComponent.Cast(m);
			if (engine)
				engine.Flood();
		}
		R3D_AutopilotComponent ap = R3D_AutopilotComponent.Cast(owner.FindComponent(R3D_AutopilotComponent));
		if (ap && ap.IsEngaged())
			ap.Disengage();
		Print(string.Format("R3D_AircraftDitchingComponent: %1 ditched, water %2 m above the origin", owner, m_fDepth), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	//! Authority: the cabin is full, the aircraft is lost
	protected void Lose(IEntity owner)
	{
		m_bLost = true;
		m_fLostAt = owner.GetWorld().GetWorldTime() / 1000.0;
		if (m_Damage && m_Damage.GetState() != EDamageState.DESTROYED)
			m_Damage.Kill(Instigator.CreateInstigator(null));
		Print(string.Format("R3D_AircraftDitchingComponent: %1 sank, water %2 m above the origin", owner, m_fDepth), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	//! Authority: everyone in the seats, and everyone standing inside the hull below the water
	protected void KillThoseInside(IEntity owner)
	{
		if (m_Compartments)
		{
			array<BaseCompartmentSlot> slots = {};
			m_Compartments.GetCompartments(slots);
			foreach (BaseCompartmentSlot slot : slots)
			{
				if (slot)
					Drown(slot.GetOccupant());
			}
		}

		vector mins, maxs;
		owner.GetBounds(mins, maxs);
		// the cabin where one is set up (else the whole model between the cabin walls, water under the tail and all)
		ADM_AirplaneControllerComponent controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		bool cabin = controller && controller.HasCabin();
		vector centre = owner.CoordToParent((mins + maxs) * 0.5);
		float radius = vector.Distance(mins, maxs) * 0.5;
		m_aFound.Clear();
		owner.GetWorld().QueryEntitiesBySphere(centre, radius, CollectCharacter);
		BaseWorld world = owner.GetWorld();
		foreach (IEntity found : m_aFound)
		{
			vector local = owner.CoordToLocal(found.GetOrigin());
			bool inside = Math.AbsFloat(local[0]) < m_fCabinHalfWidth && local[1] > mins[1] && local[1] < maxs[1] && local[2] > mins[2] && local[2] < maxs[2];
			if (cabin)
				inside = controller.IsInCabin(found);
			vector at = found.GetOrigin();
			if (inside && at[1] < world.GetOceanHeight(at[0], at[2]))
				Drown(found);
		}
	}

	protected bool CollectCharacter(IEntity e)
	{
		if (ChimeraCharacter.Cast(e))
			m_aFound.Insert(e);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void Drown(IEntity who)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(who);
		if (!character)
			return;
		SCR_CharacterDamageManagerComponent dmg = SCR_CharacterDamageManagerComponent.Cast(character.GetDamageManager());
		if (!dmg || dmg.GetState() == EDamageState.DESTROYED)
			return;
		HitZone hz = dmg.GetDefaultHitZone();
		if (!hz)
			return;
		vector hitPosDirNorm[3];
		SCR_DamageContext context = new SCR_DamageContext(EDamageType.TRUE, hz.GetMaxHealth() * 10, hitPosDirNorm, character, hz, Instigator.CreateInstigator(null), null, -1, -1);
		context.damageEffect = new SCR_DrowningDamageEffect();
		dmg.HandleDamage(context);
	}

	//------------------------------------------------------------------------------------------------
	//! Ditched (in the sea, engines flooded); replicated, so the machine simulating the physics keeps pushing it under
	bool IsDitched()
	{
		if (m_bDitched)
			return true;
		return m_fDepth > m_fFloodDepth;
	}

	bool IsLost()
	{
		return m_bLost;
	}

	//! Water above the aircraft's origin, m (negative: the origin is above the water)
	float GetWaterDepth()
	{
		return m_fDepth;
	}
}
