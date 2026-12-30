[ComponentEditorProps(category: "R3D/Aircraft", description: "Ditching: an aircraft that comes down in the sea, a lake or a river floods its engines, sinks, and is lost with everyone still inside")]
class R3D_AircraftDitchingComponentClass : ScriptComponentClass
{
}

//! What happens when an aircraft comes down in the sea, a lake or a river.
//!  - Struck: it meets the water going down at m_fWreckSinkRate or more, or at m_fWreckSpeed or more: lost at once.
//!  - Ditched: once the water reaches m_fFloodDepth above the aircraft's origin (its lowest point on the wheels), every
//!    ADM engine floods and stops for good, and the autopilot lets go.
//!  - Sinking: the aircraft is pushed down (m_fSinkWeight of its weight) so it does not float about.
//!  - Lost: once the water is m_fSubmergedDepth above the origin (the cabin is full), or m_fMaxFloatTime after ditching,
//!    the aircraft is destroyed, and everyone still inside dies: people in its seats and people standing in its hold.
//!    Who got out in time swims (vanilla drowning takes over from there).
//! Damage is dealt on the authority (it replicates); the sinking push runs where the physics is simulated.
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

	[Attribute("60", UIWidgets.EditBox, "After the aircraft is lost, keep drowning anyone in the wreck this long, seconds")]
	protected float m_fWreckCheckTime;

	[Attribute("12", UIWidgets.EditBox, "Meeting the water going down this fast (m/s) or faster destroys the aircraft; 0: never")]
	protected float m_fWreckSinkRate;

	[Attribute("90", UIWidgets.EditBox, "Meeting the water at this speed (m/s) or faster destroys the aircraft, however flat; 0: never")]
	protected float m_fWreckSpeed;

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

	static const float ASK_TIME = 1;		// s between two reports of water up to the engines
	static const float PEAK_FADE = 40;		// m/s per second: the nose is slowed by the water before the origin gets there
	static const float LOW_SERVER = 500;	// m: the server does not believe a hit further from where it has the aircraft
	static const float LOW_HIT = 10;		// m above the water: nor one from higher up than this
	static const float REACH = 0.02;		// s ahead: a fast dive is metres deep one step later
	protected bool m_bInWater;
	protected float m_fNextAsk;
	protected float m_fSpeedPeak;		// fastest of the last moments, m/s
	protected float m_fSinkPeak;		// fastest way down of the last moments, m/s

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
		bool mine = !m_Rpl || m_Rpl.IsOwner();
		if (!mine)
		{
			// what was seen here before is out of date once the aircraft comes back
			m_fSpeedPeak = 0;
			m_fSinkPeak = 0;
			m_bInWater = false;
		}
		if (now < m_fNextCheck)
			return;
		m_fNextCheck = now + m_fInterval;

		m_fDepth = DepthAt(world, owner.GetOrigin());

		// the machine that flies it says when the engines flood: elsewhere its place is partly a guess, which can dip
		// into the water while the aircraft is pulling up
		bool authority = !m_Rpl || !m_Rpl.IsProxy();
		if (mine && m_fDepth > m_fFloodDepth && !m_bDitched)
		{
			if (authority)
				Ditch(owner, now);
			else if (now >= m_fNextAsk)
			{
				m_fNextAsk = now + ASK_TIME;
				Rpc(RpcAsk_Flooded, owner.GetOrigin());
			}
		}
		if (!authority)
			return;

		if (!m_bDitched)
			return;

		if (!m_bLost && (m_fDepth > m_fSubmergedDepth || now - m_fDitchedAt > m_fMaxFloatTime))
			Lose(owner);
		if (m_bLost && now - m_fLostAt < m_fWreckCheckTime)
			KillThoseInside(owner);	// also anyone who climbs into the wreck afterwards
	}

	//------------------------------------------------------------------------------------------------
	//! Water above this point, m (negative: above the water, or no water here)
	protected float DepthAt(BaseWorld world, vector at)
	{
		float water;
		if (R3D_Water.GetSurface(world, at, water))
			return water - at[1];
		return -10000;
	}

	//------------------------------------------------------------------------------------------------
	//! Push the ditched aircraft under (where its physics runs)
	override void EOnSimulate(IEntity owner, float timeSlice)
	{
		CheckImpact(owner, timeSlice);
		if (m_fDepth <= 0 || !IsDitched())
			return;
		if (m_Rpl && !m_Rpl.IsOwner())
			return;
		Physics ph = owner.GetPhysics();
		if (!ph || !ph.IsDynamic())
			return;
		// at rest on the seabed: no more push, so that its physics can go to sleep
		if (m_fDepth > m_fSubmergedDepth && ph.GetVelocity().LengthSq() < 0.0025)
			return;
		ph.ApplyImpulse(Physics.VGravity * ph.GetMass() * m_fSinkWeight * timeSlice);
	}

	//------------------------------------------------------------------------------------------------
	//! Where the physics runs: does the aircraft meet the water too fast?
	protected void CheckImpact(IEntity owner, float timeSlice)
	{
		if (m_Rpl && !m_Rpl.IsOwner())
			return;
		BaseWorld world = owner.GetWorld();
		Physics ph = owner.GetPhysics();
		if (!ph || !ph.IsDynamic())
			return;
		vector pos = owner.GetOrigin();
		vector v = ph.GetVelocity();
		m_fSpeedPeak = Math.Max(v.Length(), m_fSpeedPeak - PEAK_FADE * timeSlice);
		m_fSinkPeak = Math.Max(-v[1], m_fSinkPeak - PEAK_FADE * timeSlice);
		bool tooFast = (m_fWreckSinkRate > 0 && m_fSinkPeak >= m_fWreckSinkRate) || (m_fWreckSpeed > 0 && m_fSpeedPeak >= m_fWreckSpeed);
		float depth = DepthAt(world, pos);
		if (m_bInWater)
		{
			m_bInWater = depth > -1;	// out again, it may come down a second time
			return;
		}
		if (depth + Math.Max(-v[1], 0) * REACH < 0)
			return;
		m_bInWater = true;
		if (!tooFast)
			return;
		if (Replication.IsServer())
			RpcAsk_Struck(m_fSpeedPeak, m_fSinkPeak, pos);
		else
			Rpc(RpcAsk_Struck, m_fSpeedPeak, m_fSinkPeak, pos);
	}

	//------------------------------------------------------------------------------------------------
	//! Authority: the machine that simulates the aircraft saw it hit the water
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_Struck(float speed, float sink, vector at)
	{
		IEntity owner = GetOwner();
		if (m_bLost || (m_Damage && m_Damage.GetState() == EDamageState.DESTROYED))
			return;
		// the place here may be some moments old, and a dive is fast
		BaseWorld world = owner.GetWorld();
		float depth = DepthAt(world, at);
		if (depth < -LOW_HIT || vector.Distance(at, owner.GetOrigin()) > LOW_SERVER)
			return;
		m_fDepth = depth;
		Print(string.Format("R3D_AircraftDitchingComponent: %1 hit the water at %2 m/s, going down %3 m/s", owner, Math.Round(speed), Math.Round(sink)), LogLevel.NORMAL);
		if (!m_bDitched)
			Ditch(owner, world.GetWorldTime() / 1000.0);
		Lose(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! Authority: the machine that flies the aircraft has water up to the engines
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_Flooded(vector at)
	{
		IEntity owner = GetOwner();
		float depth = DepthAt(owner.GetWorld(), at);
		if (m_bDitched || depth <= m_fFloodDepth || vector.Distance(at, owner.GetOrigin()) > LOW_SERVER)
			return;
		m_fDepth = depth;
		Ditch(owner, owner.GetWorld().GetWorldTime() / 1000.0);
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
		Print(string.Format("R3D_AircraftDitchingComponent: %1 lost, water %2 m above the origin", owner, m_fDepth), LogLevel.NORMAL);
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
		ADM_AirplaneControllerComponent controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		// nobody can stand inside an aircraft with no cabin set up (ADM_AirplaneControllerComponent m_vCabinMin and Max):
		// whoever swims beside it is outside
		if (!controller || !controller.HasCabin())
			return;
		vector centre = owner.CoordToParent((mins + maxs) * 0.5);
		float radius = vector.Distance(mins, maxs) * 0.5;
		m_aFound.Clear();
		owner.GetWorld().QueryEntitiesBySphere(centre, radius, CollectCharacter);
		BaseWorld world = owner.GetWorld();
		foreach (IEntity found : m_aFound)
		{
			vector at = found.GetOrigin();
			if (controller.IsInCabin(found) && DepthAt(world, at) > 0)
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
	//! Ditched (in the water, engines flooded); replicated, so the machine simulating the physics keeps pushing it under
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
