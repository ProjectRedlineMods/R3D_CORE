//! One way out of the aircraft for parachutists: a paratroop door or the cargo ramp
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sName")]
class R3D_ParachuteExit
{
	[Attribute("Door", desc: "Name, for logs and hints")]
	string m_sName;

	[Attribute("0 0 0", UIWidgets.Coords, "Where a jumper's canopy starts, in the aircraft's frame: just outside the door, clear of the hull")]
	vector m_vOffset;

	[Attribute("0", desc: "Canopy heading relative to the aircraft, degrees (a door jumper faces outboard and turns into the wind)")]
	float m_fYaw;

	[Attribute("-1", desc: "Compartment door (index in the compartment manager's door list) that must be open; -1 for none")]
	int m_iDoorIndex;

	[Attribute("", desc: "Signal that must be in range for this exit to be open, e.g. RampMain for the ramp")]
	string m_sSignal;

	[Attribute("0", desc: "Lowest signal value with the exit open")]
	float m_fSignalMin;

	[Attribute("1", desc: "Highest signal value with the exit open (e.g. the ramp signal's value when level)")]
	float m_fSignalMax;

	[Attribute("", desc: "Second signal that must be in range too, e.g. the upper cargo door above the ramp")]
	string m_sSecondSignal;

	[Attribute("0", desc: "Lowest value of the second signal with the exit open")]
	float m_fSecondMin;

	[Attribute("1", desc: "Highest value of the second signal with the exit open")]
	float m_fSecondMax;

	[Attribute("1", desc: "Jumpers can use it")]
	bool m_bPersonnel;

	[Attribute("0", desc: "Cargo is airdropped through it (the ramp)")]
	bool m_bCargo;

	[Attribute("0 0 0", UIWidgets.Coords, "Where airdropped cargo leaves, in the aircraft's frame: past the ramp's lip, below the tail")]
	vector m_vCargoOffset;

	[Attribute("0 0 0", UIWidgets.Coords, "Where the wind is heard while the exit is open in flight, in the aircraft's frame (0 0 0: no wind sound)")]
	vector m_vWindSound;

	AudioHandle m_WindHandle = AudioHandle.Invalid;
}

//! A jump light: a green "Jump" lamp above a red "Caution" lamp, as on the frame beside a paratroop door
[BaseContainerProps()]
class R3D_JumpLightFixture
{
	[Attribute("0 0 0", UIWidgets.Coords, "Red lamp, in the aircraft's frame")]
	vector m_vRed;

	[Attribute("0 0 0", UIWidgets.Coords, "Green lamp, in the aircraft's frame")]
	vector m_vGreen;

	[Attribute("0", desc: "The way both lamps face, degrees from the aircraft's nose, clockwise from above (a Spot lamp shines this way)")]
	float m_fYaw;
}

enum R3D_EJumpLight
{
	OFF,
	RED,		// "Caution": stand by, nobody jumps (a stick under way stops)
	GREEN		// "Jump": the stick jumps
}

//! Who decides when each passenger goes on the green light
enum R3D_EJumpMode
{
	LOADMASTER,	// the green light sends the whole stick, one after another
	FREE		// on the green light each passenger jumps when they choose (their seat's Jump action)
}

class R3D_ParatroopDropComponentClass : ScriptComponentClass {}

//! Paratroopers out of an aircraft: each jumper goes straight from their cargo seat into a packed canopy just outside
//! an open exit, and their static line opens it after a delay (ZEL_ParachuteComponent). Only the server sends
//! jumpers; actions ask it to: a passenger's Jump (R3D_ParachuteJumpAction) and the loadmaster's jump light
//! (R3D_JumpLightAction: green sends the stick, red stops it).
class R3D_ParatroopDropComponent : ScriptComponent
{
	[Attribute("", UIWidgets.Object, "Exits, in the order they are used")]
	protected ref array<ref R3D_ParachuteExit> m_aExits;

	[Attribute("{9B197C3BB5E6B3D9}Prefabs/ZEL_Parachutes/ZEL_Parachute_Personnel.et", UIWidgets.ResourceNamePicker, "Personnel canopy for jumpers whose faction has no entry in R3D_ParachuteCatalog", "et")]
	protected ResourceName m_PersonnelCanopy;

	[Attribute("1.5", desc: "Static line: seconds from leaving the aircraft to the canopy opening")]
	protected float m_fStaticLineDelay;

	[Attribute("120", desc: "Lowest height above ground for a jump, m (a round canopy needs about 100 m to open and slow)")]
	protected float m_fMinHeight;

	[Attribute("90", desc: "Fastest airspeed for a jump, m/s (a usual drop speed is about 65)")]
	protected float m_fMaxSpeed;

	[Attribute("0.8", desc: "Seconds between jumpers through one exit")]
	protected float m_fJumpInterval;

	[Attribute("", desc: "Passenger seats (CompartmentUniqueName, separated by spaces) of crew who stay aboard: the loadmasters, the cockpit jump seat")]
	protected string m_sCrewSeats;

	[Attribute("1", desc: "Passengers may only jump on the green light")]
	protected bool m_bNeedsGreenLight;

	[Attribute("", UIWidgets.Object, "Jump lights")]
	protected ref array<ref R3D_JumpLightFixture> m_aJumpLights;

	[Attribute("", UIWidgets.ResourceNamePicker, "Red jump lamp (a LightEntity prefab)", "et")]
	protected ResourceName m_RedLamp;

	[Attribute("", UIWidgets.ResourceNamePicker, "Green jump lamp (a LightEntity prefab)", "et")]
	protected ResourceName m_GreenLamp;

	[Attribute("{F04BB478C4D3DE45}Prefabs/ZEL_Parachutes/ZEL_Parachute_Cargo.et", UIWidgets.ResourceNamePicker, "Cargo canopy when the faction (the cargo's, else the aircraft's) has no entry in R3D_ParachuteCatalog", "et")]
	protected ResourceName m_CargoCanopy;

	[Attribute("1.5", desc: "Seconds after leaving the ramp before the cargo canopy opens (clear of the tail)")]
	protected float m_fCargoChuteDelay;

	[Attribute("1000", desc: "Cargo mass (kg) per canopy: a heavier load gets a cluster (a canopy with its own m_fMaxLoad uses that)")]
	protected float m_fMassPerCanopy;

	[Attribute("6", desc: "Speed (m/s) the cargo leaves the ramp at, rearward of the aircraft (the extraction)")]
	protected float m_fExtractSpeed;

	[Attribute("", desc: "Sound event (in the aircraft's sound component) looped at an open exit in flight: the wind")]
	protected string m_sWindEvent;

	[Attribute("25", desc: "Airspeed (m/s) from which an open exit is heard")]
	protected float m_fWindMinSpeed;

	[RplProp(onRplName: "OnJumpLightChanged")]
	protected R3D_EJumpLight m_eJumpLight = R3D_EJumpLight.OFF;

	[RplProp()]
	protected R3D_EJumpMode m_eJumpMode = R3D_EJumpMode.LOADMASTER;

	protected ref array<IEntity> m_aRedLamps = {};
	protected ref array<IEntity> m_aGreenLamps = {};
	protected ref array<string> m_aCrewSeatNames;
	protected ref map<IEntity, float> m_mJumpedAt = new map<IEntity, float>();	// server: a jumper still on the way out is not sent twice

	protected ref array<IEntity> m_aQueue = {};		// server: green-light stick still to jump
	protected int m_iNextExit;
	protected int m_iJumped;

	//------------------------------------------------------------------------------------------------
	protected float HeightAboveGround()
	{
		IEntity owner = GetOwner();
		vector pos = owner.GetOrigin();
		BaseWorld world = owner.GetWorld();
		float ground = world.GetSurfaceY(pos[0], pos[2]);
		if (world.IsOcean())
			ground = Math.Max(ground, world.GetOceanHeight(pos[0], pos[2]));
		return pos[1] - ground;
	}

	bool IsExitOpen(R3D_ParachuteExit exit)
	{
		if (!exit)
			return false;
		IEntity owner = GetOwner();
		if (exit.m_iDoorIndex >= 0)
		{
			BaseCompartmentManagerComponent seats = BaseCompartmentManagerComponent.Cast(owner.FindComponent(BaseCompartmentManagerComponent));
			if (!seats || !seats.IsDoorOpen(exit.m_iDoorIndex))
				return false;
		}
		return IsSignalWithin(exit.m_sSignal, exit.m_fSignalMin, exit.m_fSignalMax) && IsSignalWithin(exit.m_sSecondSignal, exit.m_fSecondMin, exit.m_fSecondMax);
	}

	protected bool IsSignalWithin(string signal, float least, float most)
	{
		if (signal.IsEmpty())
			return true;
		// what the ramp or door was last set to comes first: with a player at the controls the server's own copy of the
		// signal falls to 0, which reads as open on one aircraft and as closed on another
		float v;
		SignalsManagerComponent signals = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		int s = -1;
		if (signals)
			s = signals.FindSignal(signal);
		if (s >= 0)
			v = signals.GetSignalValue(s);
		ADM_AirplaneControllerComponent controller = ADM_AirplaneControllerComponent.Cast(GetOwner().FindComponent(ADM_AirplaneControllerComponent));
		if (controller && controller.IsSignalSet(signal))
			v = controller.GetSetSignal(signal, v);
		else if (s < 0)
			return false;
		return v >= least && v <= most;
	}

	//! Why a passenger cannot jump now ("" when they can): the jump light, then WhyNoJump
	string WhyNoPassengerJump()
	{
		if (m_bNeedsGreenLight && m_eJumpLight != R3D_EJumpLight.GREEN)
			return "#R3D-UI_WaitForTheGreenLight";
		return WhyNoJump();
	}

	//! As WhyNoPassengerJump, for a passenger going by their own Jump: only in free jump mode
	string WhyNoOwnJump()
	{
		if (m_eJumpMode == R3D_EJumpMode.LOADMASTER)
			return "#R3D-UI_TheLoadmasterSendsTheStick";
		return WhyNoPassengerJump();
	}

	//! Why nobody can jump now ("" when they can): no open exit, too low, too fast
	string WhyNoJump()
	{
		bool anyOpen;
		if (m_aExits)
		{
			foreach (R3D_ParachuteExit exit : m_aExits)
			{
				if (exit.m_bPersonnel && IsExitOpen(exit))
				{
					anyOpen = true;
					break;
				}
			}
		}
		if (!anyOpen)
			return "#R3D-UI_NoExitOpen";
		if (HeightAboveGround() < m_fMinHeight)
			return R3D_Reason.Make("#R3D-UI_TooLowToJump", m_fMinHeight);
		if (Airspeed() > m_fMaxSpeed)
			return R3D_Reason.Make("#R3D-UI_TooFastToJump", Math.Round(m_fMaxSpeed * 1.944));
		return "";
	}

	//! The character sits in one of this aircraft's passenger seats
	bool IsPassenger(IEntity character)
	{
		ChimeraCharacter c = ChimeraCharacter.Cast(character);
		if (!c || !c.GetCompartmentAccessComponent())
			return false;
		// the aircraft's own seats (a seat's owner may be a child entity of the aircraft, and the character's
		// compartment is only set once it has finished getting in)
		BaseCompartmentManagerComponent seats = BaseCompartmentManagerComponent.Cast(GetOwner().FindComponent(BaseCompartmentManagerComponent));
		if (!seats)
			return false;
		array<BaseCompartmentSlot> slots = {};
		seats.GetCompartments(slots);
		foreach (BaseCompartmentSlot slot : slots)
		{
			if (slot.GetOccupant() == character)
				return slot.GetType() == ECompartmentType.CARGO && !IsCrewSeat(slot);
		}
		return false;
	}

	bool IsCrewSeat(BaseCompartmentSlot seat)
	{
		if (!m_aCrewSeatNames)
		{
			m_aCrewSeatNames = {};
			m_sCrewSeats.Split(" ", m_aCrewSeatNames, true);
		}
		return m_aCrewSeatNames.Contains(seat.GetCompartmentUniqueName());
	}

	//! Passengers aboard who could jump
	int CountPassengers()
	{
		array<IEntity> people = {};
		CollectPassengers(people);
		return people.Count();
	}

	protected void CollectPassengers(notnull array<IEntity> into)
	{
		BaseCompartmentManagerComponent seats = BaseCompartmentManagerComponent.Cast(GetOwner().FindComponent(BaseCompartmentManagerComponent));
		if (!seats)
			return;
		array<BaseCompartmentSlot> slots = {};
		seats.GetCompartments(slots);
		foreach (BaseCompartmentSlot slot : slots)
		{
			if (slot.GetType() != ECompartmentType.CARGO || IsCrewSeat(slot))
				continue;
			IEntity who = slot.GetOccupant();
			if (!who || into.Contains(who))
				continue;
			CharacterControllerComponent ctl = CharacterControllerComponent.Cast(who.FindComponent(CharacterControllerComponent));
			if (ctl && ctl.IsDead())
				continue;
			into.Insert(who);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server: one passenger jumps through the next open exit: sent by the loadmaster's stick (sent), or by their own
	//! Jump (free jump mode only). Returns the canopy, or null (and why, in the log).
	IEntity Jump(IEntity character, bool sent = false)
	{
		if (!Replication.IsServer())
			return null;
		if (!IsPassenger(character))
		{
			Print(string.Format("R3D_ParatroopDropComponent: no jump: %1 is not a passenger of this aircraft", character), LogLevel.NORMAL);
			return null;
		}
		string why;
		if (sent)
			why = WhyNoPassengerJump();
		else
			why = WhyNoOwnJump();
		if (!why.IsEmpty())
		{
			Print("R3D_ParatroopDropComponent: no jump: " + why, LogLevel.NORMAL);
			return null;
		}
		// already on the way out: a remote player's move into the canopy takes a moment to come back
		float now = GetOwner().GetWorld().GetWorldTime() / 1000.0;
		if (IsOnTheWay(character))
		{
			Print(string.Format("R3D_ParatroopDropComponent: no jump: %1 is already jumping", character), LogLevel.NORMAL);
			return null;
		}
		R3D_ParachuteExit exit = NextExit();
		if (!exit)
		{
			Print("R3D_ParatroopDropComponent: no jump: no exit for jumpers is open", LogLevel.NORMAL);
			return null;
		}
		IEntity owner = GetOwner();
		vector mat[4];
		owner.GetTransform(mat);
		vector at = owner.CoordToParent(exit.m_vOffset);
		vector yawMat[3];
		Math3D.AnglesToMatrix(Vector(owner.GetYawPitchRoll()[0] + exit.m_fYaw, 0, 0), yawMat);
		vector spawn[4];
		spawn[0] = yawMat[0];
		spawn[1] = yawMat[1];
		spawn[2] = yawMat[2];
		spawn[3] = at;
		vector velocity;
		Physics ph = owner.GetPhysics();
		if (ph)
			velocity = ph.GetVelocityAt(at);
		// the canopy is the jumper's own or their faction's (R3D_ParachuteCatalog), whatever aircraft they jump from
		ResourceName canopyPrefab = CanopyFor(character);
		IEntity canopy = ZEL_ParachuteComponent.DeployAt(character, canopyPrefab, m_fStaticLineDelay, spawn, velocity);
		if (canopy)
		{
			R3D_ParachutePackComponent.GiveTo(character, ZEL_ParachuteComponent.PackOf(canopyPrefab));
			PruneJumped();
			m_mJumpedAt.Set(character, now);
			m_mCanopyOf.Set(character, canopy);
			m_iJumped++;
			Print(string.Format("R3D_ParatroopDropComponent: %1 jumped through %2 (%3 so far)", character, exit.m_sName, m_iJumped), LogLevel.NORMAL);
		}
		else
			Print(string.Format("R3D_ParatroopDropComponent: no jump: no canopy for %1 at %2", character, exit.m_sName), LogLevel.WARNING);
		return canopy;
	}

	//! The canopy somebody jumps with: of the parachute they wear, else of their faction
	ResourceName CanopyFor(IEntity character)
	{
		R3D_ParachutePackComponent pack = R3D_ParachutePackComponent.WornBy(character);
		if (pack && !pack.GetCanopy().IsEmpty())
			return pack.GetCanopy();
		return R3D_ParachuteCatalog.Personnel(R3D_ParachuteCatalog.FactionOf(character), m_PersonnelCanopy);
	}

	protected R3D_ParachuteExit NextExit()
	{
		if (!m_aExits || m_aExits.IsEmpty())
			return null;
		for (int i = 0; i < m_aExits.Count(); i++)
		{
			R3D_ParachuteExit exit = m_aExits[(m_iNextExit + i) % m_aExits.Count()];
			if (exit.m_bPersonnel && IsExitOpen(exit))
			{
				m_iNextExit = (m_iNextExit + i + 1) % m_aExits.Count();
				return exit;
			}
		}
		return null;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: green light, every passenger jumps in turn (the exits share the stick). Returns how many will jump.
	int JumpAll()
	{
		if (!Replication.IsServer())
			return 0;
		SetStickStopped(false);
		PruneJumped();
		CollectPassengers(m_aQueue);
		int n = m_aQueue.Count();
		Print(string.Format("R3D_ParatroopDropComponent: green light, %1 to jump", n), LogLevel.NORMAL);
		GetGame().GetCallqueue().Remove(JumpNext);
		if (n > 0)
			JumpNext();
		return n;
	}

	//! Sent out a moment ago, or their canopy still waits for them: a second one would pull them out of the first
	protected bool IsOnTheWay(IEntity who)
	{
		float sentAt;
		if (!m_mJumpedAt.Find(who, sentAt))
			return false;
		if (GetOwner().GetWorld().GetWorldTime() / 1000.0 - sentAt < 4)
			return true;
		IEntity canopy = m_mCanopyOf.Get(who);
		if (!canopy)
			return false;
		ZEL_ParachuteComponent chute = ZEL_ParachuteComponent.Cast(canopy.FindComponent(ZEL_ParachuteComponent));
		return chute && chute.IsWaitingForJumper();
	}
	protected ref map<IEntity, IEntity> m_mCanopyOf = new map<IEntity, IEntity>();

	//! Seconds until the last of the stick is out at the latest: through one exit, the others may close on the way
	float StickTime()
	{
		return m_aQueue.Count() * m_fJumpInterval;
	}

	//! Reservations of jumpers long gone (or deleted) are dropped: an aircraft that lives long does not collect them
	protected void PruneJumped()
	{
		array<IEntity> stale = {};
		foreach (IEntity who, float sentAt : m_mJumpedAt)
		{
			if (!who || !IsOnTheWay(who))
				stale.Insert(who);
		}
		foreach (IEntity who : stale)
		{
			m_mJumpedAt.Remove(who);
			m_mCanopyOf.Remove(who);
		}
	}

	protected void JumpNext()
	{
		while (!m_aQueue.IsEmpty())
		{
			IEntity who = m_aQueue[0];
			m_aQueue.RemoveOrdered(0);
			if (who && IsOnTheWay(who))
				continue;
			if (!who || !IsPassenger(who))
			{
				Print(string.Format("R3D_ParatroopDropComponent: %1 left the stick (no longer a passenger)", who), LogLevel.NORMAL);
				continue;
			}
			if (!WhyNoPassengerJump().IsEmpty())
			{
				// red light, exit closed, too low: the rest stay aboard
				Print("R3D_ParatroopDropComponent: stick stopped: " + WhyNoPassengerJump(), LogLevel.NORMAL);
				m_aQueue.Clear();
				SetStickStopped(true);	// under a light that is still green, green again sends them
				return;
			}
			Jump(who, true);
			break;
		}
		if (!m_aQueue.IsEmpty())
		{
			// the exits take jumpers side by side: the interval is per exit
			int open = Math.Max(1, OpenExitCount());
			GetGame().GetCallqueue().CallLater(JumpNext, m_fJumpInterval * 1000 / open);
		}
	}

	int OpenExitCount()
	{
		int n;
		if (m_aExits)
		{
			foreach (R3D_ParachuteExit exit : m_aExits)
			{
				if (exit.m_bPersonnel && IsExitOpen(exit))
					n++;
			}
		}
		return n;
	}

	int JumpedCount()
	{
		return m_iJumped;
	}

	bool IsDropping()
	{
		return !m_aQueue.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	//! Flying: off the ground and moving (cargo is airdropped, not unloaded)
	bool IsAirborne()
	{
		IEntity owner = GetOwner();
		Physics ph = owner.GetPhysics();
		if (!ph || ph.GetVelocity().Length() < 15)
			return false;
		return HeightAboveGround() > 5;
	}

	//! What the aircraft has loaded, the same on every machine (R3D_AircraftCargoComponent)
	IEntity LoadedCargo()
	{
		R3D_AircraftCargoComponent cargo = R3D_AircraftCargoComponent.Find(GetOwner());
		if (!cargo)
			return null;
		return cargo.GetCargo();
	}

	//! An open cargo exit, one that is set up (the place it leaves from) before one that is not
	protected R3D_ParachuteExit CargoExit()
	{
		if (!m_aExits)
			return null;
		R3D_ParachuteExit bare;
		foreach (R3D_ParachuteExit exit : m_aExits)
		{
			if (!exit.m_bCargo || !IsExitOpen(exit))
				continue;
			if (exit.m_vCargoOffset != vector.Zero)
				return exit;
			bare = exit;
		}
		return bare;
	}

	//! Why the cargo cannot be airdropped now ("" when it can)
	string WhyNoAirdrop()
	{
		if (!LoadedCargo())
			return "#R3D-UI_NoCargoLoaded";
		if (IsCargoLeaving())
			return "#R3D-UI_CargoLeaving";
		if (!CargoExit())
			return "#R3D-UI_LowerTheRamp";
		if (CargoExit().m_vCargoOffset == vector.Zero)	// a prefab error: the load would be let go inside the aircraft
			return "#R3D-UI_CargoExitNotSetUp";
		// a prefab error, caught here before the cargo is released: DropCargo divides by it for the canopy area
		if (m_fMassPerCanopy <= 0)
			return "#R3D-UI_CargoCanopyNotSetUp";
		if (!HasCargoCanopy())
			return "#R3D-UI_CargoCanopyNotSetUp2";
		if (HeightAboveGround() < m_fMinHeight)
			return R3D_Reason.Make("#R3D-UI_TooLow", Math.Round(HeightAboveGround()), m_fMinHeight);
		if (Airspeed() > m_fMaxSpeed)
			return R3D_Reason.Make("#R3D-UI_TooFast", Math.Round(Airspeed() * 3.6), Math.Round(m_fMaxSpeed * 3.6));
		// a vehicle with someone in it is simulated by that player's machine: the server could not throw it out cleanly
		if (CargoHasPeople(LoadedCargo()))
			return "#R3D-UI_EveryoneOutOfTheCargoFirst";
		return "";
	}

	//! The canopy the cargo would get
	protected ResourceName CargoCanopy(IEntity cargo)
	{
		// the cargo's own faction if it has one, else the aircraft's
		string faction = R3D_ParachuteCatalog.FactionOf(cargo);
		R3D_PlatformCargoComponent platform = R3D_PlatformCargoComponent.On(cargo);
		if (faction.IsEmpty() && platform)
			faction = R3D_ParachuteCatalog.FactionOf(platform.GetCargo());
		if (faction.IsEmpty())
			faction = R3D_ParachuteCatalog.FactionOf(GetOwner());
		return R3D_ParachuteCatalog.Cargo(faction, m_CargoCanopy);
	}

	//! It can be loaded and is a canopy: looked at before the cargo is let go
	protected bool HasCargoCanopy()
	{
		ResourceName canopy = CargoCanopy(LoadedCargo());
		if (canopy == m_sCheckedCanopy)
			return m_bCheckedCanopy;
		m_sCheckedCanopy = canopy;
		m_bCheckedCanopy = false;
		if (!canopy.IsEmpty())
		{
			Resource res = Resource.Load(canopy);
			m_bCheckedCanopy = res && res.IsValid() && SCR_BaseContainerTools.FindComponentSource(res, ZEL_ParachuteComponent) != null;
		}
		if (!m_bCheckedCanopy)
			Print("R3D_ParatroopDropComponent: not a cargo canopy: '" + canopy + "'", LogLevel.ERROR);
		return m_bCheckedCanopy;
	}
	protected ResourceName m_sCheckedCanopy = "?";
	protected bool m_bCheckedCanopy;

	protected bool CargoHasPeople(IEntity cargo)
	{
		if (!cargo)
			return false;
		SCR_BaseCompartmentManagerComponent seats = SCR_BaseCompartmentManagerComponent.Cast(cargo.FindComponent(SCR_BaseCompartmentManagerComponent));
		if (seats)
		{
			array<IEntity> occupants = {};
			seats.GetOccupants(occupants);
			if (!occupants.IsEmpty())
				return true;
		}
		R3D_PlatformCargoComponent platform = R3D_PlatformCargoComponent.On(cargo);
		if (platform && CargoHasPeople(platform.GetCargo()))
			return true;
		RplComponent rpl = RplComponent.Cast(cargo.FindComponent(RplComponent));
		return Replication.IsServer() && rpl && !rpl.IsOwner();
	}

	//! Airspeed, m/s: the ground velocity with the wind taken out, as the flight model and the canopies see it
	float Airspeed()
	{
		Physics ph = GetOwner().GetPhysics();
		if (!ph)
			return 0;
		vector flow = ph.GetVelocity();
		ChimeraWorld world = ChimeraWorld.CastFrom(GetOwner().GetWorld());
		TimeAndWeatherManagerEntity weather;
		if (world)
			weather = world.GetTimeAndWeatherManager();
		if (weather)
		{
			vector mat[3];
			Math3D.AnglesToMatrix(Vector(weather.GetWindDirection(), 0, 0), mat);
			flow = flow + weather.GetWindSpeed() * mat[2];
		}
		return flow.Length();
	}

	//! Continuous collision for airdropped cargo. A thin load (a 463L pallet is a few centimetres thick) comes down
	//! under its canopy at 7-8 m/s, about 12 cm a physics step: more than its thickness, so depending on where its last
	//! step before the ground fell it either stopped or passed through the terrain and fell on forever (seen in about one
	//! landing in four). With CCD the body is swept between steps, so it stops on the ground whatever its thickness.
	protected static void EnableTunnelGuard(IEntity cargo, Physics ph)
	{
		vector mins, maxs;
		cargo.GetBounds(mins, maxs);
		float thinnest = Math.Min(maxs[0] - mins[0], Math.Min(maxs[1] - mins[1], maxs[2] - mins[2]));
		if (thinnest <= 0)
			return;
		// the engine's advice: sweep once a step moves it a little less than its size; the sphere fits inside the body
		ph.EnableCCD(thinnest * 0.8, thinnest * 0.45);
	}

	//! The cargo is on its way along the floor to the ramp
	bool IsCargoLeaving()
	{
		if (m_LeavingBy)
			return true;
		R3D_AircraftCargoComponent hold = R3D_AircraftCargoComponent.Find(GetOwner());	// (the only sign on a player's machine)
		return hold && hold.IsSliding();
	}
	protected R3D_ParachuteExit m_LeavingBy;
	protected IEntity m_Leaving;
	static const float STILL_HIGH = 0.7;	// it was high and slow enough as it began: this much less will still do
	static const float STILL_SLOW = 1.3;

	//! Something has changed since the load began to roll: it stays aboard ("": it can go)
	protected string WhyStop()
	{
		if (LoadedCargo() != m_Leaving)
			return "another load";
		if (CargoExit() != m_LeavingBy)
			return "#R3D-UI_LowerTheRamp";
		if (HeightAboveGround() < m_fMinHeight * STILL_HIGH)
			return "too low";
		if (Airspeed() > m_fMaxSpeed * STILL_SLOW)
			return "too fast";
		if (CargoHasPeople(m_Leaving))
			return "#R3D-UI_EveryoneOutOfTheCargoFirst";
		return "";
	}

	//! Seconds from DropCargo until the load is over the ramp's lip
	float CargoTravelTime()
	{
		R3D_AircraftCargoComponent hold = R3D_AircraftCargoComponent.Find(GetOwner());
		R3D_ParachuteExit exit = CargoExit();
		if (!exit || !hold || !hold.GetCargo() || m_fExtractSpeed <= 0)
			return 0;
		// from rest to the extraction speed
		return 2 * vector.Distance(GetOwner().CoordToLocal(hold.GetCargo().GetOrigin()), exit.m_vCargoOffset) / m_fExtractSpeed;
	}

	//! Server: the loadmaster airdrops the cargo: it rolls out along the floor, leaves over the ramp's lip at the aircraft's
	//! speed, less the extraction, and a canopy (a cluster for a heavy load) opens once it is clear of the tail. A bare
	//! vehicle gets a platform. Returns what is on its way out (the load, or the vehicle's platform), or null.
	IEntity DropCargo()
	{
		if (!Replication.IsServer())
			return null;
		string why = WhyNoAirdrop();
		if (!why.IsEmpty())
		{
			Print("R3D_ParatroopDropComponent: no airdrop: " + why, LogLevel.NORMAL);
			return null;
		}
		R3D_AircraftCargoComponent hold = R3D_AircraftCargoComponent.Find(GetOwner());
		IEntity load = hold.GetCargo();
		if (load.Type().IsInherited(BaseVehicle))
		{
			hold.ReleaseCargo();
			load = R3D_PlatformCargoComponent.Under(load);
			hold.SetCargo(load);
		}
		m_LeavingBy = CargoExit();
		m_Leaving = load;
		float time = CargoTravelTime();
		if (time < 0.05)
			return LetCargoGo();
		hold.SlideTo(m_LeavingBy.m_vCargoOffset, time);
		GetGame().GetCallqueue().CallLater(LetCargoGo, time * 1000, false);
		return load;
	}

	//! Server: the load is over the lip
	protected IEntity LetCargoGo()
	{
		R3D_ParachuteExit exit = m_LeavingBy;
		IEntity owner = GetOwner();
		if (!exit || !owner)
			return null;
		string why = "it is gone";
		if (LoadedCargo())
			why = WhyStop();
		m_LeavingBy = null;
		m_Leaving = null;
		if (!why.IsEmpty())
		{
			Print("R3D_ParatroopDropComponent: airdrop stopped, the load stays aboard: " + why, LogLevel.NORMAL);
			R3D_AircraftCargoComponent.Find(owner).StopSlide();
			return null;
		}
		vector at = owner.CoordToParent(exit.m_vCargoOffset);
		vector velocity;
		Physics ph = owner.GetPhysics();
		if (ph)
			velocity = ph.GetVelocityAt(at);
		velocity = velocity - owner.GetTransformAxis(2) * m_fExtractSpeed;

		IEntity cargo = R3D_AircraftCargoComponent.Find(owner).ReleaseCargo();	// on every machine
		if (!cargo)
			return null;

		vector mat[4];
		owner.GetTransform(mat);
		mat[3] = at;
		cargo.SetWorldTransform(mat);
		cargo.Update();
		Physics cp = cargo.GetPhysics();
		float mass = 1000;
		if (cp)
		{
			cp.SetActive(ActiveState.ACTIVE);
			cp.SetVelocity(velocity);
			cp.SetAngularVelocity(vector.Zero);
			mass = cp.GetMass();
			EnableTunnelGuard(cargo, cp);
		}
		float canopies = Math.Max(1, mass / m_fMassPerCanopy);
		IEntity canopy = ZEL_ParachuteComponent.DeployAt(cargo, CargoCanopy(cargo), m_fCargoChuteDelay, mat, velocity);
		if (!canopy)
		{
			// (looked at beforehand, so this should not happen) back into the hold rather than let it fall
			Print("R3D_ParatroopDropComponent: no airdrop: no canopy", LogLevel.ERROR);
			if (cp)
				cp.SetVelocity(vector.Zero);
			R3D_AircraftCargoComponent.Find(owner).SetCargo(cargo);
			return null;
		}
		else
		{
			R3D_DynamicMassComponent dyn = R3D_DynamicMassComponent.Cast(owner.FindComponent(R3D_DynamicMassComponent));
			if (dyn)
				dyn.ResetInitialMassProperties();
			ZEL_ParachuteComponent chute = ZEL_ParachuteComponent.Cast(canopy.FindComponent(ZEL_ParachuteComponent));
			if (chute)
			{
				// a canopy with a load limit of its own has made its cluster already
				if (chute.GetMaxLoad() > 0)
					canopies = chute.GetAreaScale();
				else
					chute.SetAreaScale(canopies);
			}
		}
		Print(string.Format("R3D_ParatroopDropComponent: airdropped %1 (%2 kg) over %3, %4 canopies' area", cargo, Math.Round(mass), exit.m_sName, canopies), LogLevel.NORMAL);
		return cargo;
	}

	//------------------------------------------------------------------------------------------------
	R3D_EJumpLight GetJumpLight()
	{
		return m_eJumpLight;
	}

	//! Server: the loadmaster sets the jump light. Green sends every passenger out in turn; red stops the stick.
	void SetJumpLight(R3D_EJumpLight state)
	{
		if (!Replication.IsServer())
			return;
		if (state == m_eJumpLight)
		{
			// green again: sends a stick that the jump mode had stopped
			if (CanSendAgain())
				JumpAll();
			return;
		}
		m_eJumpLight = state;
		SetStickStopped(false);
		Replication.BumpMe();
		ShowJumpLight();
		Print(string.Format("R3D_ParatroopDropComponent: jump light %1", typename.EnumToString(R3D_EJumpLight, state)), LogLevel.NORMAL);
		if (state == R3D_EJumpLight.GREEN && m_eJumpMode == R3D_EJumpMode.LOADMASTER)
			JumpAll();
		else
			StopStick();
	}

	//! The light is green, the loadmaster sends them, and nobody is on the way
	bool CanSendAgain()
	{
		return m_eJumpLight == R3D_EJumpLight.GREEN && m_eJumpMode == R3D_EJumpMode.LOADMASTER && m_bStickStopped;
	}

	[RplProp()]
	protected bool m_bStickStopped;	// by a change of the jump mode, or too low or an exit closed for a moment, under a green light

	protected void SetStickStopped(bool stopped)
	{
		if (stopped == m_bStickStopped)
			return;
		m_bStickStopped = stopped;
		Replication.BumpMe();
	}

	protected void StopStick()
	{
		m_aQueue.Clear();
		GetGame().GetCallqueue().Remove(JumpNext);
	}

	R3D_EJumpMode GetJumpMode()
	{
		return m_eJumpMode;
	}

	//! Server: the loadmaster picks who decides when each passenger goes. A stick under way stops; the light stays as
	//! it is (green again sends the stick in loadmaster mode)
	void SetJumpMode(R3D_EJumpMode mode)
	{
		if (!Replication.IsServer() || mode == m_eJumpMode)
			return;
		m_eJumpMode = mode;
		Replication.BumpMe();
		StopStick();
		SetStickStopped(m_eJumpLight == R3D_EJumpLight.GREEN);
		Print(string.Format("R3D_ParatroopDropComponent: jump mode %1", typename.EnumToString(R3D_EJumpMode, mode)), LogLevel.NORMAL);
	}

	//! Lamps of one colour lit on this machine (tests)
	int CountLitLamps(bool green)
	{
		array<IEntity> lamps = m_aRedLamps;
		if (green)
			lamps = m_aGreenLamps;
		int n;
		foreach (IEntity lamp : lamps)
		{
			LightEntity light = LightEntity.Cast(lamp);
			if (light && light.IsEnabled())
				n++;
		}
		return n;
	}

	protected void OnJumpLightChanged()
	{
		ShowJumpLight();
	}

	//! Every machine that draws: the lamps of the current state lit
	protected void ShowJumpLight()
	{
		if (System.IsConsoleApp() || !m_aJumpLights || m_aJumpLights.IsEmpty())
			return;
		if (m_aRedLamps.IsEmpty() && m_aGreenLamps.IsEmpty())
			MakeLamps();
		foreach (IEntity lamp : m_aRedLamps)
			LightLamp(lamp, m_eJumpLight == R3D_EJumpLight.RED);
		foreach (IEntity lamp : m_aGreenLamps)
			LightLamp(lamp, m_eJumpLight == R3D_EJumpLight.GREEN);
	}

	protected void LightLamp(IEntity lamp, bool on)
	{
		LightEntity light = LightEntity.Cast(lamp);
		if (light)
			light.SetEnabled(on);
		if (on)
			lamp.SetFlags(EntityFlags.VISIBLE, true);
		else
			lamp.ClearFlags(EntityFlags.VISIBLE, true);
	}

	protected void MakeLamps()
	{
		foreach (R3D_JumpLightFixture fixture : m_aJumpLights)
		{
			IEntity red = MakeLamp(m_RedLamp, fixture.m_vRed, fixture.m_fYaw);
			if (red)
				m_aRedLamps.Insert(red);
			IEntity green = MakeLamp(m_GreenLamp, fixture.m_vGreen, fixture.m_fYaw);
			if (green)
				m_aGreenLamps.Insert(green);
		}
	}

	//! A local lamp (not replicated: each machine makes its own) riding on the aircraft
	protected IEntity MakeLamp(ResourceName prefab, vector offset, float yaw)
	{
		if (prefab.IsEmpty())
			return null;
		Resource res = Resource.Load(prefab);
		if (!res || !res.IsValid())
			return null;
		IEntity owner = GetOwner();
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		owner.GetTransform(sp.Transform);
		sp.Transform[3] = owner.CoordToParent(offset);
		IEntity lamp = GetGame().SpawnEntityPrefabLocal(res, owner.GetWorld(), sp);
		if (!lamp)
			return null;
		owner.AddChild(lamp, -1, EAddChildFlags.AUTO_TRANSFORM);
		vector local[4];
		Math3D.AnglesToMatrix(Vector(yaw, 0, 0), local);
		local[3] = offset;
		lamp.SetLocalTransform(local);
		return lamp;
	}

	override void OnPostInit(IEntity owner)
	{
		// the lamps are made once the aircraft is in the world (and dark until the loadmaster sets them)
		GetGame().GetCallqueue().CallLater(ShowJumpLight, 500);
		if (!System.IsConsoleApp() && !m_sWindEvent.IsEmpty())
			GetGame().GetCallqueue().CallLater(UpdateWind, 500, true);
	}

	//------------------------------------------------------------------------------------------------
	//! Every machine that plays sound: the wind loops at each exit that is open while the aircraft flies fast enough,
	//! and stops when the exit closes or the aircraft slows (the door and ramp states reach every machine)
	protected void UpdateWind()
	{
		if (!m_aExits)
			return;
		IEntity owner = GetOwner();
		SoundComponent sound = SoundComponent.Cast(owner.FindComponent(SoundComponent));
		if (!sound)
			return;
		float speed = Airspeed();
		foreach (R3D_ParachuteExit exit : m_aExits)
		{
			if (exit.m_vWindSound == vector.Zero)
				continue;
			bool want = speed >= m_fWindMinSpeed && IsExitOpen(exit);
			bool playing = exit.m_WindHandle != AudioHandle.Invalid && sound.IsHandleValid(exit.m_WindHandle);
			if (want && !playing)
				exit.m_WindHandle = sound.SoundEventOffset(m_sWindEvent, exit.m_vWindSound);
			else if (!want && playing)
			{
				sound.Terminate(exit.m_WindHandle);
				exit.m_WindHandle = AudioHandle.Invalid;
			}
		}
	}

	//! Exits whose wind is playing on this machine (tests)
	int CountWindSounds()
	{
		int n;
		SoundComponent sound = SoundComponent.Cast(GetOwner().FindComponent(SoundComponent));
		if (!sound || !m_aExits)
			return 0;
		foreach (R3D_ParachuteExit exit : m_aExits)
		{
			if (exit.m_WindHandle != AudioHandle.Invalid && sound.IsHandleValid(exit.m_WindHandle))
				n++;
		}
		return n;
	}

	override void OnDelete(IEntity owner)
	{
		GetGame().GetCallqueue().Remove(JumpNext);
		GetGame().GetCallqueue().Remove(LetCargoGo);
		GetGame().GetCallqueue().Remove(ShowJumpLight);
		GetGame().GetCallqueue().Remove(UpdateWind);
		SoundComponent sound = SoundComponent.Cast(owner.FindComponent(SoundComponent));
		if (sound && m_aExits)
		{
			foreach (R3D_ParachuteExit exit : m_aExits)
			{
				if (exit.m_WindHandle != AudioHandle.Invalid)
					sound.Terminate(exit.m_WindHandle);
			}
		}
		foreach (IEntity lamp : m_aRedLamps)
			SCR_EntityHelper.DeleteEntityAndChildren(lamp);
		foreach (IEntity lamp : m_aGreenLamps)
			SCR_EntityHelper.DeleteEntityAndChildren(lamp);
	}
}

//------------------------------------------------------------------------------------------------
//! A passenger's "Jump": out through the next open exit under a static-line canopy
class R3D_ParachuteJumpAction : ScriptedUserAction
{
	protected R3D_ParatroopDropComponent m_Drop;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Drop = R3D_ParatroopDropComponent.Cast(pOwnerEntity.FindComponent(R3D_ParatroopDropComponent));
	}

	//! Only in free jump mode, to a passenger in this seat's context (in loadmaster mode the green light sends them)
	override bool CanBeShownScript(IEntity user)
	{
		return m_Drop && m_Drop.GetJumpMode() == R3D_EJumpMode.FREE && m_Drop.IsPassenger(user);
	}

	override bool CanBePerformedScript(IEntity user)
	{
		if (!m_Drop)
			return false;
		string why = m_Drop.WhyNoOwnJump();
		if (!why.IsEmpty())
		{
			SetCannotPerformReason(R3D_Reason.Show(why));
			return false;
		}
		return true;
	}

	override bool GetActionNameScript(out string outName)
	{
		outName = "#R3D-UI_Jump";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		// sent to every machine; only the server moves people
		if (m_Drop && Replication.IsServer())
			m_Drop.Jump(pUserEntity);
	}
}

//------------------------------------------------------------------------------------------------
//! The jump light switch, for anyone aboard: one action per state (Red, Green, Off), shown when it would change the light.
//! For aircraft without a loadmaster computer.
class R3D_JumpLightAction : ScriptedUserAction
{
	[Attribute("2", UIWidgets.ComboBox, "Sets the jump light to", enums: ParamEnumArray.FromEnum(R3D_EJumpLight))]
	protected R3D_EJumpLight m_eSetTo;

	protected R3D_ParatroopDropComponent m_Drop;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Drop = R3D_ParatroopDropComponent.Cast(pOwnerEntity.FindComponent(R3D_ParatroopDropComponent));
	}

	override bool CanBeShownScript(IEntity user)
	{
		return m_Drop && (m_Drop.GetJumpLight() != m_eSetTo || (m_eSetTo == R3D_EJumpLight.GREEN && m_Drop.CanSendAgain()));
	}

	override bool CanBePerformedScript(IEntity user)
	{
		if (!m_Drop)
			return false;
		string crew = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.ABOARD);
		if (!crew.IsEmpty())
		{
			SetCannotPerformReason(crew);
			return false;
		}
		// green needs a way out and a safe height and speed (the passengers would be refused one by one)
		if (m_eSetTo == R3D_EJumpLight.GREEN)
		{
			string why = m_Drop.WhyNoJump();
			if (!why.IsEmpty())
			{
				SetCannotPerformReason(R3D_Reason.Show(why));
				return false;
			}
		}
		return true;
	}

	override bool GetActionNameScript(out string outName)
	{
		if (m_eSetTo == R3D_EJumpLight.GREEN && m_Drop.GetJumpMode() == R3D_EJumpMode.FREE)
			outName = WidgetManager.Translate("#R3D-UI_JumpLightJUMP", m_Drop.CountPassengers());
		else if (m_eSetTo == R3D_EJumpLight.GREEN)
			outName = WidgetManager.Translate("#R3D-UI_JumpLightJUMP2", m_Drop.CountPassengers());
		else if (m_eSetTo == R3D_EJumpLight.RED)
			outName = "#R3D-UI_JumpLightCAUTION";
		else
			outName = "#R3D-UI_JumpLightOff";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (m_Drop && R3D_CrewAccess.TakeAction(pOwnerEntity))
			m_Drop.SetJumpLight(m_eSetTo);
	}
}

//------------------------------------------------------------------------------------------------
//! The loadmaster's jump mode: one action per mode, shown when it would change it
class R3D_JumpModeAction : ScriptedUserAction
{
	[Attribute("1", UIWidgets.ComboBox, "Sets the jump mode to", enums: ParamEnumArray.FromEnum(R3D_EJumpMode))]
	protected R3D_EJumpMode m_eSetTo;

	protected R3D_ParatroopDropComponent m_Drop;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Drop = R3D_ParatroopDropComponent.Cast(pOwnerEntity.FindComponent(R3D_ParatroopDropComponent));
	}

	override bool CanBeShownScript(IEntity user)
	{
		return m_Drop && m_Drop.GetJumpMode() != m_eSetTo;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		string crew = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.CREW);
		if (crew.IsEmpty())
			return true;
		SetCannotPerformReason(crew);
		return false;
	}

	override bool GetActionNameScript(out string outName)
	{
		if (m_eSetTo == R3D_EJumpMode.FREE)
			outName = "#R3D-UI_JumpModeFreeJump";
		else
			outName = "#R3D-UI_JumpModeLoadmaster";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (m_Drop && R3D_CrewAccess.TakeAction(pOwnerEntity))
			m_Drop.SetJumpMode(m_eSetTo);
	}
}

//------------------------------------------------------------------------------------------------
//! The loadmaster airdrops the loaded cargo (a vehicle or a pallet) over the ramp, under a canopy
class R3D_AirdropCargoAction : ScriptedUserAction
{
	protected R3D_ParatroopDropComponent m_Drop;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Drop = R3D_ParatroopDropComponent.Cast(pOwnerEntity.FindComponent(R3D_ParatroopDropComponent));
	}

	override bool CanBeShownScript(IEntity user)
	{
		return m_Drop && m_Drop.LoadedCargo() && m_Drop.IsAirborne();
	}

	override bool CanBePerformedScript(IEntity user)
	{
		if (!m_Drop)
			return false;
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.CREW);
		if (why.IsEmpty())
			why = m_Drop.WhyNoAirdrop();
		if (!why.IsEmpty())
		{
			SetCannotPerformReason(R3D_Reason.Show(why));
			return false;
		}
		return true;
	}

	override bool GetActionNameScript(out string outName)
	{
		outName = "#R3D-UI_AirdropCargo";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (m_Drop && R3D_CrewAccess.TakeAction(pOwnerEntity))
			m_Drop.DropCargo();
	}
}