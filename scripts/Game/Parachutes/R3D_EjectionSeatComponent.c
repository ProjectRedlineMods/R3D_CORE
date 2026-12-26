class R3D_EjectionSeatComponentClass : ScriptGameComponentClass {}

//! Ejection seats. Goes on the aircraft prefab; everything that flies afterwards is ZEL_ParachuteComponent:
//! 1. the pilot holds the eject key (R3D_AirplaneEject) or uses R3D_EjectAction; the server is asked
//! 2. the cockpit canopy goes (m_sCanopyBones shrink away on every machine)
//! 3. m_fCanopyDelay later each occupied ejection seat leaves in turn, m_fSeatInterval apart: the occupant goes straight
//!    from the seat into a packed parachute, which is launched along the aircraft's up axis
//! 4. the parachute opens after m_fOpenDelay, once it is slow enough (or the ground is near), and lands like any other
//! The parachute is the occupant's faction's (R3D_ParachuteCatalog). A seat works once; it cannot be boarded afterwards.
//!
//! Only the server ejects anyone. Other scripts (a mission, an AI crew) call EjectAll() or EjectSeat() there.
class R3D_EjectionSeatComponent : ScriptGameComponent
{
	[Attribute("", desc: "Ejection seats (CompartmentUniqueName, or the slot's name), separated by spaces, in the order they leave; empty: every pilot seat", category: "Seats")]
	protected string m_sSeats;

	[Attribute("0 0 0", UIWidgets.Coords, "Where the parachute starts against its occupant, in the aircraft's frame", category: "Seats")]
	protected vector m_vStartOffset;

	[Attribute("0.5", desc: "Seconds between two seats leaving", category: "Seats")]
	protected float m_fSeatInterval;

	[Attribute("1", desc: "Ejecting also works while the aircraft is on the ground", category: "Seats")]
	protected bool m_bOnGround;

	[Attribute("", desc: "Bones of the cockpit canopy, separated by spaces: gone once someone has ejected (empty: the canopy stays)", category: "Cockpit canopy")]
	protected string m_sCanopyBones;

	[Attribute("0.3", desc: "Seconds from the canopy going to the first seat leaving", category: "Cockpit canopy")]
	protected float m_fCanopyDelay;

	[Attribute("", UIWidgets.ResourceNamePicker, "Particles once where the canopy was, as it goes", "ptc", category: "Cockpit canopy")]
	protected ResourceName m_sCanopyEffect;

	[Attribute("0 0 0", UIWidgets.Coords, "Where those particles start, in the aircraft's frame", category: "Cockpit canopy")]
	protected vector m_vCanopyEffectOffset;

	[Attribute("", UIWidgets.ResourceNamePicker, "The aircraft's own ejection seat: it goes up under the occupant and falls away when the parachute opens. A model, or a prefab with Hierarchy and without RplComponent and RigidBody (empty: no seat is shown)", "xob et", category: "Seat model")]
	protected ResourceName m_sSeatModel;

	[Attribute("0 0 0", UIWidgets.Coords, "Where the seat model sits against the origin (feet) of the occupant under the packed parachute: right, up, forward", category: "Seat model")]
	protected vector m_vSeatModelOffset;

	[Attribute("0 0 0", UIWidgets.Coords, "How the seat model is turned against the aircraft (yaw pitch roll, degrees)", category: "Seat model")]
	protected vector m_vSeatModelAngles;

	[Attribute("", desc: "Bones of the seats in the cockpit, separated by spaces, in the order the seats leave: each is gone once its seat has left (empty: they stay)", category: "Seat model")]
	protected string m_sSeatBones;

	[Attribute("110", desc: "Acceleration of the launch along the aircraft's up axis, m/s2", category: "Launch")]
	protected float m_fLaunchAcceleration;

	[Attribute("0.4", desc: "Seconds the launch lasts (110 m/s2 for 0.4 s: about 60 m up from standing still)", category: "Launch")]
	protected float m_fLaunchTime;

	[Attribute("{0F364F4CD1D72350}Particles/Weapon/Trail_PG7VL.ptc", UIWidgets.ResourceNamePicker, "Particles trailing from the seat during the launch", "ptc", category: "Launch")]
	protected ResourceName m_sLaunchEffect;

	[Attribute("{3D36027A37FD85EC}Particles/Weapon/Muzzle_Rocket_Pod_UB1657_Back.ptc", UIWidgets.ResourceNamePicker, "Particles once at the seat as it leaves", "ptc", category: "Launch")]
	protected ResourceName m_sBlastEffect;

	[Attribute("0 0 0", UIWidgets.Coords, "Where both launch particles start, against the occupant (right, up, forward): the bottom of the seat", category: "Launch")]
	protected vector m_vLaunchEffectOffset;

	[Attribute("{4623A5BCFEA997F1}Sounds/Weapons/AircraftWeapons/RocketPods/Weapons_RocketPods_Generic_Shot.acp", UIWidgets.ResourceNamePicker, "Audio project with the launch sound", "acp", category: "Launch")]
	protected ResourceName m_sLaunchSound;

	[Attribute("SOUND_SHOT", desc: "Sound event of the launch in that audio project", category: "Launch")]
	protected string m_sLaunchSoundEvent;

	[Attribute("{9B197C3BB5E6B3D9}Prefabs/ZEL_Parachutes/ZEL_Parachute_Personnel.et", UIWidgets.ResourceNamePicker, "Parachute for an occupant whose faction has no entry in R3D_ParachuteCatalog", "et", category: "Parachute")]
	protected ResourceName m_sParachute;

	[Attribute("1.2", desc: "Shortest time from launch to the parachute opening, s", category: "Parachute")]
	protected float m_fOpenDelay;

	[Attribute("100", desc: "The parachute waits until the airspeed is below this, m/s", category: "Parachute")]
	protected float m_fOpenMaxSpeed;

	[Attribute("150", desc: "... but opens at any speed when coming down below this height above ground, m", category: "Parachute")]
	protected float m_fOpenAnywayBelow;

	[Attribute("1.5", desc: "Seconds the parachute takes to fill", category: "Parachute")]
	protected float m_fOpenTime;

	[Attribute("0.7", desc: "Drag area of seat and occupant before the parachute opens, m2", category: "Parachute")]
	protected float m_fSeatDragArea;

	[Attribute("1", desc: "Seconds the eject key is held", category: "Controls")]
	protected float m_fHoldTime;

	static const string EJECT_ACTION = "R3D_AirplaneEject";
	static const float BOARD_TIME = 4.5;		// s until the first look whether the occupant got away
	static const float BOARD_AGAIN = 0.5;		// s between looks while the parachute still waits for them

	[RplProp(onRplName: "OnCanopyChanged")]
	protected bool m_bCanopyGone;
	[RplProp(onRplName: "OnEjectedChanged")]
	protected int m_iUsedSeats;					// bit n: seat n of GetSeats has left

	protected ref array<string> m_aSeatNames = {};
	protected ref array<string> m_aBoneNames = {};
	protected ref array<string> m_aSeatBoneNames = {};
	protected ref array<int> m_aQueue = {};		// server: seats still to leave (index in GetSeats)
	protected ZEL_ParachuteComponent m_Leaving;	// server: the parachute whose occupant is still boarding
	protected vector m_vLeftFrom;
	protected float m_fLeavingSince;
	protected float m_fNextLaunchAt;			// server: world time, s
	protected bool m_bTicking;					// server: LaunchNext is scheduled
	protected int m_iClosedSeats;				// this machine: seats this component has made inaccessible
	protected int m_iHiddenSeats;				// this machine: seats whose bones are shrunk away
	protected bool m_bStateShown;
	protected float m_fHeld;
	protected bool m_bKeySpent;					// asked for already: the key has to be let go first

	//------------------------------------------------------------------------------------------------
	static R3D_EjectionSeatComponent Find(IEntity aircraft)
	{
		if (!aircraft)
			return null;
		return R3D_EjectionSeatComponent.Cast(aircraft.FindComponent(R3D_EjectionSeatComponent));
	}

	//! The ejection seats, in the order they leave (the same on every machine)
	void GetSeats(notnull array<BaseCompartmentSlot> seats)
	{
		seats.Clear();
		BaseCompartmentManagerComponent manager = BaseCompartmentManagerComponent.Cast(GetOwner().FindComponent(BaseCompartmentManagerComponent));
		if (!manager)
			return;
		array<BaseCompartmentSlot> slots = {};
		manager.GetCompartments(slots);
		if (m_aSeatNames.IsEmpty())
		{
			foreach (BaseCompartmentSlot slot : slots)
			{
				if (slot.GetType() == ECompartmentType.PILOT)
					seats.Insert(slot);
			}
			return;
		}
		foreach (string name : m_aSeatNames)
		{
			foreach (BaseCompartmentSlot slot : slots)
			{
				if (slot.GetCompartmentUniqueName() != name && slot.GetCompartmentName() != name)
					continue;
				seats.Insert(slot);
				break;
			}
		}
	}

	//! Index in GetSeats of the seat this character sits in, -1 when it is not an ejection seat of this aircraft
	int SeatOf(IEntity character)
	{
		if (!character)
			return -1;
		array<BaseCompartmentSlot> seats = {};
		GetSeats(seats);
		foreach (int i, BaseCompartmentSlot seat : seats)
		{
			if (seat.GetOccupant() == character)
				return i;
		}
		return -1;
	}

	bool IsSeatUsed(int seat)
	{
		return (m_iUsedSeats & (1 << seat)) != 0;
	}

	//! Someone has ejected, or is about to
	bool IsEjecting()
	{
		return m_bCanopyGone;
	}

	protected static const float LAUNCHING_TIME = 5;	// s
	protected float m_fCanopyGoneAt = -1000;			// on this machine, s

	//! The canopy has just gone and the seats are on their way: nobody may leave another way now, or the seat would leave
	//! empty. Ends by itself, so an occupant whose ejection failed can still get out.
	bool IsLaunching()
	{
		return m_bCanopyGone && Now() - m_fCanopyGoneAt < LAUNCHING_TIME;
	}

	//! Why this character cannot eject now ("" when they can)
	string WhyNoEject(IEntity character)
	{
		int seat = SeatOf(character);
		if (seat < 0)
			return "#R3D-UI_NotInAnEjectionSeat";
		if (IsSeatUsed(seat) || m_aQueue.Contains(seat))
			return "#R3D-UI_AlreadyEjecting";
		if (IsOnTheWay(character))
			return "#R3D-UI_NotInAnEjectionSeat";
		CharacterControllerComponent ctl = CharacterControllerComponent.Cast(character.FindComponent(CharacterControllerComponent));
		if (!ctl || ctl.GetLifeState() != ECharacterLifeState.ALIVE)
			return "#R3D-UI_NotConscious";
		vector pos = character.GetOrigin();
		BaseWorld world = GetOwner().GetWorld();
		if (world.IsOcean() && pos[1] < world.GetOceanHeight(pos[0], pos[2]))
			return "#R3D-UI_UnderWater";
		if (!m_bOnGround && HeightAboveGround() < 5)
			return "#R3D-UI_NotOnTheGround";
		return "";
	}

	//! Climbing in or out: the seat already or still counts as taken, but nobody sits in it
	protected bool IsOnTheWay(IEntity character)
	{
		ChimeraCharacter c = ChimeraCharacter.Cast(character);
		if (!c || !c.GetCompartmentAccessComponent())
			return false;
		return c.GetCompartmentAccessComponent().IsGettingIn() || c.GetCompartmentAccessComponent().IsGettingOut();
	}

	protected float HeightAboveGround()
	{
		vector pos = GetOwner().GetOrigin();
		BaseWorld world = GetOwner().GetWorld();
		float ground = world.GetSurfaceY(pos[0], pos[2]);
		if (world.IsOcean())
			ground = Math.Max(ground, world.GetOceanHeight(pos[0], pos[2]));
		return pos[1] - ground;
	}

	//------------------------------------------------------------------------------------------------
	//! The aircraft's simulating machine or the server: the pilot ejects, and everyone else in an ejection seat with them
	void RequestEject()
	{
		if (Replication.IsServer())
			EjectAll();
		else
			Rpc(RpcAsk_Eject);
	}

	protected ref R3D_CallLimit m_EjectLimit = new R3D_CallLimit(2, 4);

	//! Only the machine that owns the aircraft (its pilot's) can send this
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_Eject()
	{
		if (!m_EjectLimit.TakeNow())
			return;
		// the pilot may have passed out, gone under water or left since they asked
		array<BaseCompartmentSlot> seats = {};
		GetSeats(seats);
		foreach (BaseCompartmentSlot seat : seats)
		{
			IEntity occupant = seat.GetOccupant();
			if (occupant && seat.GetType() == ECompartmentType.PILOT && WhyNoEject(occupant).IsEmpty())
			{
				EjectAll();
				return;
			}
		}
	}

	//! Server: every occupied ejection seat leaves, in order. Occupants who are unconscious go too, the dead stay.
	//! Returns how many will leave.
	int EjectAll()
	{
		if (!Replication.IsServer())
			return 0;
		array<BaseCompartmentSlot> seats = {};
		GetSeats(seats);
		int n;
		foreach (int i, BaseCompartmentSlot seat : seats)
		{
			if (EjectSeat(i))
				n++;
		}
		return n;
	}

	//! Server: one seat leaves (its index in GetSeats), after any that are already on their way out
	bool EjectSeat(int seat)
	{
		if (!Replication.IsServer() || IsSeatUsed(seat) || m_aQueue.Contains(seat))
			return false;
		if (!m_bOnGround && HeightAboveGround() < 5)
			return false;
		if (!LivingOccupant(seat) || IsOnTheWay(LivingOccupant(seat)))
			return false;
		m_aQueue.Insert(seat);
		if (!m_bCanopyGone)
		{
			m_bCanopyGone = true;
			Replication.BumpMe();
			OnCanopyChanged();
			m_fNextLaunchAt = Now() + m_fCanopyDelay;
		}
		if (!m_bTicking)
		{
			m_bTicking = true;
			GetGame().GetCallqueue().CallLater(LaunchNext, 0, true);
		}
		return true;
	}

	protected float Now()
	{
		return GetOwner().GetWorld().GetWorldTime() / 1000.0;
	}

	protected IEntity LivingOccupant(int seat)
	{
		array<BaseCompartmentSlot> seats = {};
		GetSeats(seats);
		if (!seats.IsIndexValid(seat))
			return null;
		IEntity occupant = seats[seat].GetOccupant();
		if (!occupant)
			return null;
		CharacterControllerComponent ctl = CharacterControllerComponent.Cast(occupant.FindComponent(CharacterControllerComponent));
		if (!ctl || ctl.IsDead())
			return null;
		return occupant;
	}

	//! Every frame while seats are leaving: the next one goes m_fSeatInterval after the last one has really left
	protected void LaunchNext()
	{
		if (m_fLeavingSince > 0)
		{
			if (m_Leaving && m_Leaving.JumperAboard())
			{
				m_fLeavingSince = 0;
				m_fNextLaunchAt = Now() + m_fSeatInterval;
				SendLaunched();
			}
			else if (!m_Leaving || Now() - m_fLeavingSince > BOARD_TIME)
				m_fLeavingSince = 0;
			return;
		}
		if (m_aQueue.IsEmpty())
		{
			m_bTicking = false;
			GetGame().GetCallqueue().Remove(LaunchNext);
			return;
		}
		if (Now() < m_fNextLaunchAt)
			return;
		int seat = m_aQueue[0];
		m_aQueue.RemoveOrdered(0);
		Launch(seat);
	}

	protected void SendLaunched()
	{
		RplId id = RplId.Invalid();
		RplComponent rpl = RplComponent.Cast(m_Leaving.GetOwner().FindComponent(RplComponent));
		if (rpl)
			id = rpl.Id();
		RpcDo_Launched(id, m_vLeftFrom);
		Rpc(RpcDo_Launched, id, m_vLeftFrom);
	}

	protected bool Launch(int seat)
	{
		IEntity occupant = LivingOccupant(seat);
		if (!occupant)
			return false;
		IEntity owner = GetOwner();
		vector mat[4];
		owner.GetWorldTransform(mat);
		mat[3] = occupant.GetOrigin() + owner.VectorToParent(m_vStartOffset);
		vector velocity;
		Physics ph = owner.GetPhysics();
		if (ph)
			velocity = ph.GetVelocityAt(mat[3]);

		R3D_CanopyLaunch launch = new R3D_CanopyLaunch();
		launch.m_vAcceleration = mat[1] * m_fLaunchAcceleration;
		launch.m_fTime = m_fLaunchTime;
		launch.m_fPackedArea = m_fSeatDragArea;
		launch.m_fOpenMaxSpeed = m_fOpenMaxSpeed;
		launch.m_fOpenAnywayBelow = m_fOpenAnywayBelow;
		launch.m_fOpenTime = m_fOpenTime;

		ResourceName prefab = R3D_ParachuteCatalog.Personnel(R3D_ParachuteCatalog.FactionOf(occupant), m_sParachute);
		// 0 would open it inside the cockpit
		IEntity parachute = ZEL_ParachuteComponent.DeployAt(occupant, prefab, Math.Max(m_fOpenDelay, 0.1), mat, velocity, launch);
		if (!parachute)
			return false;
		Print(string.Format("R3D_EjectionSeatComponent: %1 ejects from seat %2 at %3 m/s, %4 m above ground", occupant, seat, Math.Round(velocity.Length()), Math.Round(HeightAboveGround())), LogLevel.NORMAL);
		m_iUsedSeats = m_iUsedSeats | (1 << seat);
		OnEjectedChanged();
		Replication.BumpMe();

		m_Leaving = ZEL_ParachuteComponent.Cast(parachute.FindComponent(ZEL_ParachuteComponent));
		m_vLeftFrom = mat[3];
		m_fLeavingSince = Now();
		GetGame().GetCallqueue().CallLater(CheckLeft, BOARD_TIME * 1000, false, seat, occupant, parachute);
		return true;
	}

	//! Server: an occupant who is still in the seat (their machine did not answer) can try again
	protected void CheckLeft(int seat, IEntity occupant, IEntity parachute)
	{
		if (!occupant || SeatOf(occupant) != seat)
			return;
		if (parachute)
		{
			// never two for one occupant
			GetGame().GetCallqueue().CallLater(CheckLeft, BOARD_AGAIN * 1000, false, seat, occupant, parachute);
			return;
		}
		Print(string.Format("R3D_EjectionSeatComponent: %1 is still in seat %2: the seat is usable again", occupant, seat), LogLevel.WARNING);
		m_iUsedSeats = m_iUsedSeats & ~(1 << seat);
		OnEjectedChanged();
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	// Every machine

	//! Used seats cannot be boarded. Only seats closed here are opened again: something else may have closed others.
	protected void OnEjectedChanged()
	{
		array<BaseCompartmentSlot> seats = {};
		GetSeats(seats);
		foreach (int i, BaseCompartmentSlot seat : seats)
		{
			int bit = 1 << i;
			bool closed = (m_iClosedSeats & bit) != 0;
			if (closed == IsSeatUsed(i))
				continue;
			seat.SetCompartmentAccessible(closed);
			m_iClosedSeats = m_iClosedSeats ^ bit;
		}
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_Launched(RplId parachute, vector at)
	{
		if (System.IsConsoleApp())
			return;
		at = at + GetOwner().VectorToParent(m_vLaunchEffectOffset);
		if (!m_sLaunchSound.IsEmpty())
		{
			vector mat[4];
			Math3D.MatrixIdentity4(mat);
			mat[3] = at;
			AudioSystem.PlayEvent(m_sLaunchSound, m_sLaunchSoundEvent, mat);
		}
		if (!m_sBlastEffect.IsEmpty())
		{
			ParticleEffectEntitySpawnParams blast = new ParticleEffectEntitySpawnParams();
			blast.TransformMode = ETransformMode.WORLD;
			Math3D.AnglesToMatrix("0 90 0", blast.Transform);
			blast.Transform[3] = at;
			ParticleEffectEntity.SpawnParticleEffect(m_sBlastEffect, blast);
		}
		if (!m_sLaunchEffect.IsEmpty() || !m_sSeatModel.IsEmpty())
			StartTrail(parachute, 0);
	}

	//! Every machine, as the canopy goes. Someone who joins later does not see the particles.
	protected void OnCanopyChanged()
	{
		if (m_bCanopyGone)
			m_fCanopyGoneAt = Now();
		if (!m_bCanopyGone || m_sCanopyEffect.IsEmpty() || System.IsConsoleApp() || (!m_bStateShown && !Replication.IsServer()))
			return;
		ParticleEffectEntitySpawnParams spawn = new ParticleEffectEntitySpawnParams();
		spawn.TransformMode = ETransformMode.WORLD;
		GetOwner().GetWorldTransform(spawn.Transform);
		spawn.Transform[3] = GetOwner().CoordToParent(m_vCanopyEffectOffset);
		ParticleEffectEntity.SpawnParticleEffect(m_sCanopyEffect, spawn);
	}

	//! The seat model and the trail, on the parachute. It can reach this machine a moment after the message
	protected void StartTrail(RplId parachute, int tries)
	{
		RplComponent rpl = RplComponent.Cast(Replication.FindItem(parachute));
		if (!rpl)
		{
			if (tries < 60)
				GetGame().GetCallqueue().CallLater(StartTrail, 50, false, parachute, tries + 1);
			return;
		}
		if (!m_sSeatModel.IsEmpty())
			R3D_EjectedSeat.Show(rpl.GetEntity(), m_sSeatModel, m_vSeatModelOffset, m_vSeatModelAngles);
		// half a second late the push is over: no trail any more
		if (m_sLaunchEffect.IsEmpty() || tries > 10)
			return;
		ParticleEffectEntitySpawnParams spawn = new ParticleEffectEntitySpawnParams();
		spawn.Parent = rpl.GetEntity();
		spawn.UseFrameEvent = true;
		// the trail points out of the effect's forward axis: down, out of the bottom of the seat
		Math3D.AnglesToMatrix("0 -90 0", spawn.Transform);
		spawn.Transform[3] = m_vLaunchEffectOffset;
		ParticleEffectEntity trail = ParticleEffectEntity.SpawnParticleEffect(m_sLaunchEffect, spawn);
		if (trail)
			GetGame().GetCallqueue().CallLater(StopTrail, m_fLaunchTime * 1000, false, trail);
	}

	protected static void StopTrail(ParticleEffectEntity trail)
	{
		if (trail)
			trail.StopEmission();
	}

	//! The bones of the canopy and of the seats that have left, shrunk to nothing. Set every frame: the aircraft's
	//! animation writes them too.
	protected void HideBones(IEntity owner)
	{
		if (m_bCanopyGone)
		{
			foreach (string name : m_aBoneNames)
				ScaleBone(owner, name, 0.001);
		}
		array<BaseCompartmentSlot> seats = {};
		if (!m_aSeatBoneNames.IsEmpty())
			GetSeats(seats);
		foreach (int i, string seatBone : m_aSeatBoneNames)
		{
			int bit = 1 << i;
			if (IsSeatUsed(i))
			{
				// still sitting in it: the seat leaves with them
				if (!(m_iHiddenSeats & bit) && i < seats.Count() && seats[i].GetOccupant())
					continue;
				ScaleBone(owner, seatBone, 0.001);
				m_iHiddenSeats = m_iHiddenSeats | bit;
			}
			else if (m_iHiddenSeats & bit)
			{
				// the occupant did not leave after all
				ScaleBone(owner, seatBone, 1);
				m_iHiddenSeats = m_iHiddenSeats & ~bit;
			}
		}
	}

	protected void ScaleBone(IEntity owner, string name, float scale)
	{
		Animation anim = owner.GetAnimation();
		if (!anim)
			return;
		TNodeId bone = anim.GetBoneIndex(name);
		if (bone == -1)	// a bone id is a hash: it can be negative
			return;
		vector mat[4];
		Math3D.MatrixIdentity4(mat);
		for (int i = 0; i < 3; i++)
			mat[i] = mat[i] * scale;
		anim.SetBoneMatrix(owner, bone, mat);
	}

	//! The local player flies this aircraft from an ejection seat and holds the eject key
	protected void UpdateKey(float timeSlice)
	{
		InputManager input = GetGame().GetInputManager();
		if (!input || input.GetActionValue(EJECT_ACTION) < 0.5)
		{
			m_fHeld = 0;
			m_bKeySpent = false;
			return;
		}
		if (m_bKeySpent)
			return;
		IEntity character = SCR_PlayerController.GetLocalControlledEntity();
		int seat = SeatOf(character);
		if (seat < 0)
			return;
		m_fHeld += timeSlice;
		if (m_fHeld < m_fHoldTime)
			return;
		m_bKeySpent = true;
		string why = WhyNoEject(character);
		if (why.IsEmpty())
			RequestEject();
		else
			SCR_HintManagerComponent.ShowCustomHint(why, "EJECT", 2, true);
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (System.IsConsoleApp())
			return;
		// for someone who joins later: the seats used before
		if (!m_bStateShown)
		{
			m_bStateShown = true;
			OnEjectedChanged();
		}
		UpdateKey(timeSlice);
	}

	//! After the aircraft's animation has placed its bones for this frame
	override void EOnPostFrame(IEntity owner, float timeSlice)
	{
		if ((m_bCanopyGone || m_iHiddenSeats != 0) && !System.IsConsoleApp())
			HideBones(owner);
	}

	override event protected bool OnTicksOnRemoteProxy() { return true; };

	override void OnPostInit(IEntity owner)
	{
		m_sSeats.Split(" ", m_aSeatNames, true);
		m_sCanopyBones.Split(" ", m_aBoneNames, true);
		m_sSeatBones.Split(" ", m_aSeatBoneNames, true);
		SetEventMask(owner, EntityEvent.FRAME | EntityEvent.POSTFRAME);
	}

	override void OnDelete(IEntity owner)
	{
		ScriptCallQueue queue = GetGame().GetCallqueue();
		queue.Remove(LaunchNext);
		queue.Remove(CheckLeft);
		queue.Remove(StartTrail);
	}
}

//------------------------------------------------------------------------------------------------
//! "Eject" in the cockpit (an ejection handle): everyone in an ejection seat leaves. For any occupant of one, so also
//! for crew who are not flying. Set a Duration of about 1 s on it in the prefab, against pressing it by mistake.
class R3D_EjectAction : ScriptedUserAction
{
	protected R3D_EjectionSeatComponent m_Seats;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Seats = R3D_EjectionSeatComponent.Find(pOwnerEntity);
	}

	override bool CanBeShownScript(IEntity user)
	{
		return m_Seats && m_Seats.SeatOf(user) >= 0;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		if (!m_Seats)
			return false;
		string why = m_Seats.WhyNoEject(user);
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}

	override bool GetActionNameScript(out string outName)
	{
		outName = "#R3D-UI_Eject";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		// sent to every machine; only the server moves people
		if (m_Seats && Replication.IsServer() && m_Seats.WhyNoEject(pUserEntity).IsEmpty())
			m_Seats.EjectAll();
	}
}
