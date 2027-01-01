//! Arma Reforger. An operator sends a sight line, never a launch or a projectile transform.
[BaseContainerProps()]
class R3D_SideDesk
{
	[Attribute()] string m_sSeat;
	[Attribute()] string m_sSensor;
	[Attribute()] string m_sDefault;
	[Attribute()] ref array<string> m_aSystems;
}

//! Private to the server. A replacement occupant always starts with a new lease.
class R3D_SideOperator
{
	IEntity m_User;
	int m_iPlayer;
	int m_iChoice = -1;
	int m_iSequence = -1;
	vector m_vRequest;
	vector m_vAim;
	vector m_vLocal;
	IEntity m_Vehicle;
	bool m_bVehicle;
	bool m_bLock;
	bool m_bTrigger;
	bool m_bAll;
	bool m_bWaitRelease;
	bool m_bValid;
	bool m_bAligned;
	float m_fAge;
	float m_fNotice;
	int m_iNotice;
}

class R3D_SideStationComponentClass : R3D_AircraftFrameComponentClass
{
}

class R3D_SideStationComponent : R3D_AircraftFrameComponent
{
	[Attribute()] protected ref array<ref R3D_SideDesk> m_aDesks;
	[Attribute()] protected ref array<float> m_aFov;
	[Attribute()] protected float m_fTrace;
	[Attribute()] protected float m_fLens;
	[Attribute("", UIWidgets.ResourceNamePicker, "Local desk pane", "et")] ResourceName m_sScreenPane;
	[Attribute()] ref array<vector> m_aScreens;
	// Per desk (choice + 1, occupied/locked, notice), world fix and per system
	// (remaining rounds, state, turn direction), (time of flight, countdown, spare).
	[RplProp()] protected ref array<vector> m_aDesk = {};
	[RplProp()] protected ref array<vector> m_aFix = {};
	[RplProp()] protected ref array<vector> m_aVelocity = {};
	[RplProp()] protected ref array<vector> m_aStatus = {};
	[RplProp()] protected ref array<vector> m_aTimer = {};
	[RplProp()] protected vector m_vOrbit;
	[RplProp()] protected float m_fRadius;
	protected ref array<ref R3D_SideOperator> m_aOps = {};
	protected ref array<BaseCompartmentSlot> m_aSeats = {};
	protected BaseCompartmentManagerComponent m_Manager;
	protected R3D_SideMountComponent m_Director;
	protected bool m_bTest;
	protected bool m_bActive;
	protected float m_fPoll;
	protected int m_iLocal = -1;
	protected int m_iMode;
	protected int m_iZoom;
	protected bool m_bFull;
	protected bool m_bLimit;
	protected vector m_vLook;
	protected vector m_vAnchor;
	protected float m_fSend;
	protected int m_iSerial;
	protected int m_iKeys;
	protected bool m_bDown;
	protected bool m_bScripted;
	protected bool m_bLive = true;
	protected ref R3D_SideDisplay m_Display;
	protected float m_fLockTap;
	protected static R3D_SideStationComponent s_Local;
	protected vector m_vLastFix;
	protected vector m_vPicture;
	protected float m_fFixAge;

	static bool LocalActive()
	{
		if (!s_Local)
			return false;
		MenuManager menus = GetGame().GetMenuManager();
		return !menus || (!menus.IsAnyMenuOpen() && !menus.IsAnyDialogOpen());
	}

	string SensorName(int seat)
	{
		if (m_aDesks.IsIndexValid(seat))
			return m_aDesks[seat].m_sSensor;
		return "";
	}

	void TestLive(bool enabled)
	{
		if (m_bTest)
			m_bLive = enabled;
	}

	void TestZoom(int index)
	{
		if (m_bTest && m_aFov.IsIndexValid(index))
			m_iZoom = index;
	}

	void TestMode(int mode)
	{
		if (m_bTest && mode >= 0 && mode <= 2)
			m_iMode = mode;
	}

	void TestAll()
	{
		if (m_bTest)
			Send(5);
	}

	void TestNext()
	{
		if (m_bTest)
			Send(6);
	}

	void TestOrbit()
	{
		if (m_bTest)
			Send(3);
	}

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!GetGame().InPlayMode() || !m_aDesks || m_aDesks.IsEmpty() || !m_aFov || m_aFov.IsEmpty() || m_fTrace <= 0)
			return;
		m_Manager = BaseCompartmentManagerComponent.Cast(owner.FindComponent(BaseCompartmentManagerComponent));
		m_Director = R3D_SideMountComponent.Cast(owner.FindComponent(R3D_SideMountComponent));
		if (!m_Manager || !m_Director)
			return;
		m_bTest = R3D_TestSwitch.IsOn("r3dStationTest") || R3D_TestSwitch.IsOn("r3dStationView");
		foreach (R3D_SideDesk config : m_aDesks)
		{
			m_aSeats.Insert(null);
			m_aOps.Insert(null);
			if (Replication.IsServer())
			{
				m_aDesk.Insert(vector.Zero);
				m_aFix.Insert(vector.Zero);
				m_aVelocity.Insert(vector.Zero);
			}
		}
		SetEventMask(owner, EntityEvent.FRAME);
	}

	int Seat() { return m_iLocal; }
	bool Full() { return m_bFull; }
	int Mode() { return m_iMode; }
	float Fov() { return m_aFov[m_iZoom]; }
	vector Direction() { return m_vLook; }
	bool AtLimit() { return m_bLimit; }
	bool Manned(int seat) { return m_aDesk.IsIndexValid(seat) && m_aDesk[seat][1] > 0; }
	bool Locked(int seat) { return m_aDesk.IsIndexValid(seat) && (m_aDesk[seat][1] == 2 || m_aDesk[seat][1] == 4); }
	bool All(int seat) { return m_aDesk.IsIndexValid(seat) && m_aDesk[seat][1] >= 3; }
	vector Orbit() { return m_vOrbit; }
	float Radius() { return m_fRadius; }

	vector Aim(int seat)
	{
		if (m_aFix.IsIndexValid(seat))
			return m_aFix[seat];
		return vector.Zero;
	}

	int Choice(int seat)
	{
		if (m_aDesk.IsIndexValid(seat))
			return m_aDesk[seat][0] - 1;
		return -1;
	}

	int Holder(int system)
	{
		if (system >= 0)
		{
			foreach (int i, vector info : m_aDesk)
				if (info[0] == system + 1)
					return i;
		}
		return -1;
	}

	string SlotName(int index)
	{
		R3D_SideMount mount = m_Director.At(index);
		if (mount)
			return mount.m_Config.m_sSlot;
		return "";
	}

	string State(int system)
	{
		if (!m_aStatus.IsIndexValid(system))
			return "OFF";
		switch (m_aStatus[system][1])
		{
			case 1: return "FOLLOWING";
			case 2: return "READY";
			case 3: return "LIMIT";
			case 4: return "RANGE";
			case 5: return "BLOCKED";
			case 6: return "FRIENDLIES NEAR";
			case 7: return "EMPTY";
		}
		return "IDLE";
	}

	int Rounds(int system)
	{
		if (m_aStatus.IsIndexValid(system))
			return m_aStatus[system][0];
		return 0;
	}

	int Turn(int system)
	{
		if (m_aStatus.IsIndexValid(system))
			return m_aStatus[system][2];
		return 0;
	}

	float FlightTime(int system)
	{
		if (m_aTimer.IsIndexValid(system))
			return m_aTimer[system][0];
		return 0;
	}

	float Countdown(int system)
	{
		if (m_aTimer.IsIndexValid(system))
			return m_aTimer[system][1];
		return 0;
	}

	string Message()
	{
		if (!m_aDesk.IsIndexValid(m_iLocal))
			return "";
		switch (m_aDesk[m_iLocal][2])
		{
			case 8: return "OTHER SEAT OCCUPIED";
			case 9: return "CREW SPLIT RESTORED";
			case 10: return "ASSIGNED TO OTHER SEAT";
			case 1: return "SYSTEM IN USE";
			case 2: return "NO GROUND CONTACT";
			case 3: return "ORBIT UPDATED";
			case 4: return "OTHER FLIGHT ORDERS";
			case 5: return "ORBIT NOT ACTIVE";
			case 6: return "OUTSIDE FLIGHT AREA";
			case 7: return "PILOT ORBIT UPDATED";
		}
		return "";
	}

	protected R3D_SideMount Sensor(int seat)
	{
		return m_Director.At(m_Director.IndexOf(m_aDesks[seat].m_sSensor));
	}

	vector Eye()
	{
		if (m_iLocal >= 0)
		{
			R3D_SideMount sensor = Sensor(m_iLocal);
			if (sensor && sensor.m_Part)
				return sensor.m_Part.GetOrigin() + m_vLook * m_fLens;
		}
		return GetOwner().GetOrigin();
	}

	//! Resolve registered sub-compartments lazily. On proxies the seat child can arrive later.
	protected BaseCompartmentSlot Slot(int seat)
	{
		if (!m_aSeats[seat])
			m_aSeats[seat] = m_Manager.FindCompartmentByName(m_aDesks[seat].m_sSeat);
		return m_aSeats[seat];
	}

	protected int FindSeat(IEntity user)
	{
		BaseCompartmentSlot slot = R3D_CrewAccess.SeatIn(GetOwner(), user);
		if (!slot || !R3D_CrewAccess.IsFit(user))
			return -1;
		foreach (int i, R3D_SideDesk desk : m_aDesks)
		{
			if (desk.m_sSeat == slot.GetCompartmentUniqueName())
			{
				m_aSeats[i] = slot;
				return i;
			}
		}
		return -1;
	}

	protected void Publish(int seat)
	{
		m_aVelocity[seat] = vector.Zero;
		R3D_SideOperator op = m_aOps[seat];
		if (!op)
		{
			m_aDesk[seat] = vector.Zero;
			m_aFix[seat] = vector.Zero;
		}
		else
		{
			int state = 1;
			if (op.m_bLock)
				state = 2;
			if (op.m_bAll)
				state += 2;
			m_aDesk[seat] = Vector(op.m_iChoice + 1, state, op.m_iNotice);
			m_aFix[seat] = vector.Zero;
			if (op.m_bValid)
				m_aFix[seat] = op.m_vAim;
			if (op.m_bLock && op.m_Vehicle && op.m_Vehicle.GetPhysics())
				m_aVelocity[seat] = op.m_Vehicle.GetPhysics().GetVelocityAt(op.m_vAim);
		}
	}

	protected void Notify(int seat, int message)
	{
		m_aOps[seat].m_iNotice = message;
		m_aOps[seat].m_fNotice = 3;
		Publish(seat);
		Replication.BumpMe();
	}

	protected bool Alone(int seat)
	{
		foreach (int i, R3D_SideDesk desk : m_aDesks)
		{
			if (i == seat)
				continue;
			BaseCompartmentSlot other = Slot(i);
			if (!other || other.GetOccupant())
				return false;
		}
		return true;
	}

	protected bool Assigned(int seat, int system)
	{
		R3D_SideDesk desk = m_aDesks[seat];
		return desk.m_aSystems && desk.m_aSystems.Contains(SlotName(system));
	}

	protected void Split(int seat, bool notify)
	{
		R3D_SideOperator op = m_aOps[seat];
		op.m_bAll = false;
		op.m_bWaitRelease = op.m_bTrigger;
		op.m_bTrigger = false;
		Choose(seat, m_Director.IndexOf(m_aDesks[seat].m_sDefault));
		if (notify)
			Notify(seat, 9);
	}

	protected void ToggleAll(int seat)
	{
		if (!Alone(seat))
		{
			Notify(seat, 8);
			return;
		}
		if (m_aOps[seat].m_bAll)
			Split(seat, false);
		else
		{
			m_aOps[seat].m_bAll = true;
			Notify(seat, 0);
		}
		if (m_bTest)
			PrintFormat("R3DOP ALL seat=%1 enabled=%2", seat, All(seat));
	}

	protected void NextSystem(int seat)
	{
		for (int i = 1; i <= m_Director.Count(); i++)
		{
			int index = Choice(seat) + i;
			if (index >= m_Director.Count())
				index -= m_Director.Count();
			if (!m_Director.At(index).m_Config.m_bSensor && (All(seat) || Assigned(seat, index)))
			{
				Choose(seat, index);
				return;
			}
		}
	}

	protected void Choose(int seat, int system)
	{
		R3D_SideOperator op = m_aOps[seat];
		R3D_SideMount mount = m_Director.At(system);
		if (!op || (system != -1 && (!mount || mount.m_Config.m_bSensor)))
			return;
		if (system != -1 && !Assigned(seat, system) && !(op.m_bAll && Alone(seat)))
		{
			Notify(seat, 10);
			return;
		}
		if (system != -1 && Holder(system) != -1 && Holder(system) != seat)
		{
			Notify(seat, 1);
			return;
		}
		if (op.m_iChoice != system)
		{
			m_Director.ChangeOwner(op.m_iChoice);
			m_Director.ChangeOwner(system);
			op.m_iChoice = system;
			op.m_bTrigger = false;
			op.m_iNotice = 0;
			if (m_bTest)
				PrintFormat("R3DOP CHOICE seat=%1 system=%2", seat, system);
		}
		Publish(seat);
		Replication.BumpMe();
	}

	protected void Release(int seat)
	{
		if (!m_aOps[seat])
			return;
		m_Director.ChangeOwner(m_aOps[seat].m_iChoice);
		m_aOps[seat] = null;
		Publish(seat);
		if (m_bTest)
			PrintFormat("R3DOP RELEASE seat=%1", seat);
		Replication.BumpMe();
	}

	protected R3D_SideOperator Enrol(int seat, IEntity user, int id)
	{
		Release(seat);
		foreach (int i, R3D_SideOperator other : m_aOps)
			if (i != seat && other && other.m_bAll)
				Split(i, true);
		R3D_SideOperator op = new R3D_SideOperator();
		m_aOps[seat] = op;
		op.m_User = user;
		op.m_iPlayer = id;
		op.m_vRequest = Initial(seat);
		Choose(seat, m_Director.IndexOf(m_aDesks[seat].m_sDefault));
		m_bActive = true;
		if (m_bTest)
			PrintFormat("R3DOP ENTER seat=%1 id=%2", seat, id);
		return op;
	}

	protected vector Initial(int seat)
	{
		vector centre = m_Director.Centre();
		if (centre != vector.Zero)
			return centre;
		vector p = GetOwner().GetOrigin();
		vector left = -GetOwner().GetTransformAxis(0);
		left[1] = 0;
		return p + left.Normalized() * m_fTrace * 0.35 - Vector(0, m_fTrace * 0.22, 0);
	}

	// Convert an inertial sight line into the joint envelope on each machine.
	// Even an untrusted remote point cannot move the server sight outside it.
	protected vector Constrain(R3D_SideMount sensor, vector look, out bool limit, bool display = false)
	{
		vector d = sensor.m_Part.VectorToLocal(look.Normalized());
		float yaw = Math.Atan2(d[0], d[2]) * Math.RAD2DEG;
		float pitch = Math.Asin(Math.Clamp(d[1], -1, 1)) * Math.RAD2DEG;
		float y = Math.Clamp(yaw, sensor.m_vYaw[0], sensor.m_vYaw[1]);
		float p = Math.Clamp(pitch, sensor.m_vPitch[0], sensor.m_vPitch[1]);
		limit = Math.AbsFloat(yaw - y) > 0.001 || Math.AbsFloat(pitch - p) > 0.001;
		if (!limit)
		{
			if (display)
				limit = yaw - sensor.m_vYaw[0] < 0.05 || sensor.m_vYaw[1] - yaw < 0.05 || pitch - sensor.m_vPitch[0] < 0.05 || sensor.m_vPitch[1] - pitch < 0.05;
			return look.Normalized();
		}
		y *= Math.DEG2RAD;
		p *= Math.DEG2RAD;
		return sensor.m_Part.VectorToParent(Vector(Math.Sin(y) * Math.Cos(p), Math.Sin(p), Math.Cos(y) * Math.Cos(p)));
	}

	protected bool TraceSight(vector origin, vector dir, out vector hit, out IEntity vehicle)
	{
		TraceParam ray = new TraceParam();
		ray.Flags = TraceFlags.WORLD | TraceFlags.ENTS | TraceFlags.OCEAN;
		ray.LayerMask = EPhysicsLayerPresets.Projectile;
		ray.Exclude = GetOwner();
		ray.Start = origin + dir * m_fLens;
		ray.End = origin + dir * m_fTrace;
		float t = GetOwner().GetWorld().TraceMove(ray, null);
		hit = ray.Start + (ray.End - ray.Start) * t;
		if (t >= 1 || t <= 0)
			return false;
		if (ray.TraceEnt)
		{
			IEntity root = ray.TraceEnt.GetRootParent();
			if (root == GetOwner())
				return false;
			vehicle = Vehicle.Cast(root);
		}
		return true;
	}

	protected void Acquire(int seat, R3D_SideOperator op, bool lock)
	{
		R3D_SideMount sensor = Sensor(seat);
		if (!sensor || !m_Director.Bind(sensor))
			return;
		vector origin = sensor.m_Part.GetOrigin();
		vector line = op.m_vRequest - origin;
		bool limit;
		vector dir = Constrain(sensor, line, limit);
		op.m_bValid = false;
		op.m_bLock = false;
		op.m_bVehicle = false;
		op.m_Vehicle = null;
		op.m_vAim = origin + dir * m_fTrace;
		if (limit || line.LengthSq() < 1)
			return;
		vector hit;
		IEntity vehicle;
		if (!TraceSight(origin, dir, hit, vehicle))
			return;
		op.m_vAim = hit;
		op.m_bValid = true;
		op.m_bLock = lock;
		if (vehicle)
		{
			op.m_Vehicle = vehicle;
			op.m_bVehicle = true;
			op.m_vLocal = vehicle.CoordToLocal(hit);
		}
	}

	// Called only from the player's own controller or the local test driver on the authority.
	void Receive(IEntity user, int seat, int sequence, vector request, bool held, int eventCode)
	{
		if (!Replication.IsServer() || !m_aOps.IsIndexValid(seat) || seat != FindSeat(user))
			return;
		int id = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(user);
		if (id <= 0 && !m_bTest && System.IsConsoleApp())
			return;
		R3D_SideOperator op = m_aOps[seat];
		if (!op || op.m_User != user)
			op = Enrol(seat, user, id);
		if (sequence <= op.m_iSequence && eventCode == 0)
			return;
		if (sequence > op.m_iSequence)
		{
			op.m_iSequence = sequence;
			op.m_fAge = 0;
			if (!held)
				op.m_bWaitRelease = false;
			op.m_bTrigger = held && !op.m_bWaitRelease;
			if (!op.m_bLock)
				op.m_vRequest = request;
		}
		if (eventCode >= 10)
			Choose(seat, eventCode - 11);
		else if (eventCode == 1 || eventCode == 2)
		{
			op.m_vRequest = request;
			m_Director.ChangeOwner(op.m_iChoice);
			Acquire(seat, op, eventCode == 1);
			if (eventCode == 1 && !op.m_bLock)
				Notify(seat, 2);
			Publish(seat);
			Replication.BumpMe();
		}
		else if (eventCode == 5)
			ToggleAll(seat);
		else if (eventCode == 6)
			NextSystem(seat);
		else if (eventCode == 3)
			RequestOrbit(seat, op);
		else if (!op.m_bLock)
			Acquire(seat, op, false);
	}

	// Called before the shared director chooses between a manual fix and an AI order.
	bool Tick(float dt, bool healthy)
	{
		if (!m_Manager || !m_Director || m_aOps.IsEmpty())
			return false;
		m_fPoll -= dt;
		if (!m_bActive && m_fPoll > 0)
			return false;
		m_fPoll = 0.25;
		bool active;
		foreach (int seat, R3D_SideOperator op : m_aOps)
		{
			BaseCompartmentSlot slot = Slot(seat);
			IEntity user;
			if (slot && healthy)
				user = slot.GetOccupant();
			if (!user || !R3D_CrewAccess.IsFit(user))
			{
				Release(seat);
				continue;
			}
			int id = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(user);
			if (op && (op.m_User != user || op.m_iPlayer != id || (id > 0 && GetGame().GetPlayerManager().GetPlayerControlledEntity(id) != user)))
			{
				Release(seat);
				continue;
			}
			if (!op)
			{
				if (id > 0)
					Enrol(seat, user, id);
				active = active || id > 0;
				continue;
			}
			if (op.m_bAll && !Alone(seat))
				Split(seat, true);
			op.m_fAge += dt;
			if (op.m_fAge > 0.35)
				op.m_bTrigger = false;
			// Shader compilation or a stalled client can pause input for seconds.
			// Stop its trigger, but never transfer its slot to AI while still seated.
			if (op.m_fAge > 1.5 && id > 0 && !GetGame().GetPlayerManager().GetPlayerController(id))
			{
				Release(seat);
				continue;
			}
			if (op.m_fNotice > 0)
			{
				op.m_fNotice -= dt;
				if (op.m_fNotice <= 0)
					op.m_iNotice = 0;
			}
			active = true;
			op.m_bAligned = false;
			R3D_SideMount sensor = Sensor(seat);
			if (!sensor || !m_Director.Bind(sensor) || sensor.Occupied())
				continue;
			if (op.m_bVehicle)
			{
				if (op.m_Vehicle)
					op.m_vAim = op.m_Vehicle.CoordToParent(op.m_vLocal);
				else
				{
					op.m_bLock = false;
					op.m_bValid = false;
				}
			}
			if (op.m_vAim == vector.Zero)
				Acquire(seat, op, false);
			op.m_bAligned = sensor.Point(op.m_vAim - sensor.m_Part.GetOrigin(), dt);
		}
		m_bActive = active;
		return active;
	}

	bool OwnsSensor(string name)
	{
		foreach (int i, R3D_SideDesk config : m_aDesks)
			if (m_aOps[i] && config.m_sSensor == name)
				return true;
		return false;
	}

	R3D_SideOperator Operator(int seat)
	{
		if (m_aOps.IsIndexValid(seat))
			return m_aOps[seat];
		return null;
	}

	void Sync(array<ref R3D_SideMount> mounts)
	{
		if (!m_bActive)
			return;
		foreach (int i, R3D_SideOperator op : m_aOps)
			Publish(i);
		foreach (int n, R3D_SideMount mount : mounts)
		{
			if (!m_aStatus.IsIndexValid(n))
			{
				m_aStatus.Insert(vector.Zero);
				m_aTimer.Insert(vector.Zero);
			}
			m_aStatus[n] = Vector(mount.Rounds(), mount.m_iStatus, mount.m_iTurn);
			m_aTimer[n] = Vector(mount.m_fFlight, mount.m_fCountdown, 0);
		}
		UpdateOrbit();
		Replication.BumpMe();
	}

	protected void Send(int code = 0)
	{
		SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (!pc || m_iLocal < 0)
			return;
		m_iSerial++;
		if (Replication.IsServer())
			Receive(pc.GetControlledEntity(), m_iLocal, m_iSerial, m_vAnchor, m_bDown, code);
		else
			pc.R3D_SightInput(Replication.FindId(this), m_iLocal, m_iSerial, m_vAnchor, m_bDown, code);
	}

	//! A simulated input device for dedicated tests. No client path to change seat,
	//! target or magazine state outside the same validation as physical controls.
	void TestInput(int seat, vector worldPoint, int system, bool lock, bool trigger, bool full)
	{
		if (!m_bTest || !m_aOps.IsIndexValid(seat))
			return;
		bool bot = Replication.IsServer() && System.IsConsoleApp();
		if (!bot && m_iLocal != seat)
			return;
		int code;
		if (Choice(seat) != system)
			code = 11 + system;
		else if (Locked(seat) != lock)
		{
			code = 2;
			if (lock)
				code = 1;
		}
		if (bot)
		{
			BaseCompartmentSlot slot = Slot(seat);
			if (slot && slot.GetOccupant() && GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(slot.GetOccupant()) <= 0)
			{
				m_iSerial++;
				Receive(slot.GetOccupant(), seat, m_iSerial, worldPoint, trigger, code);
			}
			return;
		}
		m_bScripted = true;
		m_bFull = full;
		m_bDown = trigger;
		m_vAnchor = worldPoint;
		if (code != 0)
			Send(code);
	}

	protected bool Press(InputManager im, string action, int bit)
	{
		bool was = (m_iKeys & bit) != 0;
		bool down = im.GetActionValue(action) > 0.5;
		if (down)
			m_iKeys |= bit;
		else
			m_iKeys &= ~bit;
		return down && !was;
	}

	protected void HandleInput(float dt, R3D_SideMount sensor)
	{
		InputManager im = GetGame().GetInputManager();
		MenuManager menus = GetGame().GetMenuManager();
		if (!im || (menus && (menus.IsAnyMenuOpen() || menus.IsAnyDialogOpen())))
		{
			m_fLockTap = 0;
			if (m_bDown)
			{
				m_bDown = false;
				Send(4);
			}
			return;
		}
		im.ActivateContext("R3D_SideStationContext");
		if (Press(im, "R3D_SideView", 1))
			m_bFull = !m_bFull;
		if (Press(im, "R3D_SideMode", 2))
			m_iMode = (m_iMode + 1) % 3;
		// Voice uses a hold or a double tap. Defer a single short tap.
		if (Press(im, "R3D_SideLock", 4))
		{
			if (m_fLockTap > 0)
				m_fLockTap = 0;
			else
				m_fLockTap = 0.33;
		}
		if (m_fLockTap > 0 && m_fLockTap <= dt)
		{
			if (Locked(m_iLocal))
				Send(2);
			else
				Send(1);
		}
		m_fLockTap = Math.Max(0, m_fLockTap - dt);
		if (Press(im, "R3D_SideAll", 512))
			Send(5);
		if (Press(im, "R3D_SideNext", 1024))
			Send(6);
		if (Press(im, "R3D_SideOrbit", 8))
			Send(3);
		for (int i = 0; i < 3; i++)
		{
			if (Press(im, "R3D_SidePick" + string.Format("%1", i + 1), 16 << i))
			{
				if (Choice(m_iLocal) == i)
					Send(10);
				else
					Send(11 + i);
			}
		}
		if (Press(im, "R3D_SideZoomIn", 128))
			m_iZoom = Math.Min(m_iZoom + 1, m_aFov.Count() - 1);
		if (Press(im, "R3D_SideZoomOut", 256))
			m_iZoom = Math.Max(m_iZoom - 1, 0);
		bool held = im.GetActionValue("R3D_SideTrigger") > 0.5;
		if (held != m_bDown)
		{
			m_bDown = held;
			Send(4);
		}
		if (!m_bFull && (Locked(m_iLocal) || im.GetActionValue("Freelook") > 0))
			return;
		im.ActivateContext("R3D_SideAxesContext");
		if (Locked(m_iLocal))
			return;
		// Alt retains the free head view at the desk. In full screen the
		// sensor alone consumes relative motion.
		float dx = im.GetActionValue("R3D_SidePan") * 0.002 + im.GetActionValue("R3D_SideStickX") * dt * 1.8;
		float dy = im.GetActionValue("R3D_SideTilt") * 0.002 + im.GetActionValue("R3D_SideStickY") * dt * 1.8;
		if (dx == 0 && dy == 0)
			return;
		vector origin = sensor.m_Part.GetOrigin();
		vector dir = (m_vAnchor - origin).Normalized();
		vector right = Vector(dir[2], 0, -dir[0]).Normalized();
		vector up = dir * right;
		dir = Constrain(sensor, dir + (right * dx + up * dy) * Fov() * Math.DEG2RAD, m_bLimit);
		IEntity vehicle;
		TraceSight(origin, dir, m_vAnchor, vehicle);
	}

	// Only the picture bridges the time between server fixes. The director
	// and every lock, unlock and orbit request still use the confirmed point.
	protected vector PicturePoint(int seat, float dt)
	{
		if (!Locked(seat) || Aim(seat) == vector.Zero || !m_aVelocity.IsIndexValid(seat))
		{
			m_vLastFix = vector.Zero;
			return m_vAnchor;
		}
		vector speed = m_aVelocity[seat];
		if (m_vLastFix == vector.Zero || vector.DistanceSq(m_vLastFix, m_vAnchor) > 2500 || dt > 0.25)
			m_vPicture = m_vAnchor;
		if (m_vLastFix != m_vAnchor)
			m_fFixAge = 0;
		m_vLastFix = m_vAnchor;
		if (m_fFixAge < 0.16)
			m_vPicture += speed * dt;
		m_fFixAge = Math.Min(m_fFixAge + dt, 0.16);
		vector prediction = m_vAnchor + speed * m_fFixAge;
		m_vPicture += (prediction - m_vPicture) * Math.Clamp(dt * 14, 0, 1);
		return m_vPicture;
	}

	protected void Leave()
	{
		if (s_Local == this)
			s_Local = null;
		m_vLastFix = vector.Zero;
		if (m_Display)
			m_Display.Close();
		m_Display = null;
		m_fLockTap = 0;
		m_iLocal = -1;
		m_iMode = 0;
		m_iZoom = 0;
		m_iKeys = 0;
		m_bFull = false;
		m_bDown = false;
		m_bScripted = false;
		m_fSend = 0;
	}

	override protected void EOnFrame(IEntity owner, float timeSlice)
	{
		if (System.IsConsoleApp())
			return;
		PlayerController pc = GetGame().GetPlayerController();
		int seat = -1;
		if (pc && pc.GetControlledEntity() && !m_Director.IsLost())
			seat = FindSeat(pc.GetControlledEntity());
		if (m_iLocal != seat)
		{
			Leave();
			if (seat >= 0)
			{
				m_iLocal = seat;
				s_Local = this;
				m_vAnchor = Initial(seat);
				m_bLive = true;
			}
		}
		if (m_iLocal < 0)
			return;
		R3D_SideMount sensor = Sensor(seat);
		if (!sensor || !m_Director.Bind(sensor))
			return;
		if (!m_bScripted)
			HandleInput(timeSlice, sensor);
		vector origin = sensor.m_Part.GetOrigin();
		if (Locked(seat) && Aim(seat) != vector.Zero)
			m_vAnchor = Aim(seat);
		m_vLook = Constrain(sensor, PicturePoint(seat, timeSlice) - origin, m_bLimit, true);
		if (m_bLimit && !Locked(seat))
			m_vAnchor = origin + m_vLook * m_fTrace;
		m_fSend -= timeSlice;
		if (m_fSend <= 0)
		{
			m_fSend = 0.1;
			Send();
		}
		if (!m_bLive)
		{
			if (m_Display)
				m_Display.Close();
			m_Display = null;
			return;
		}
		if (!m_Display)
			m_Display = new R3D_SideDisplay();
		m_Display.Update(this, timeSlice);
	}

	override void OnDelete(IEntity owner)
	{
		Leave();
		super.OnDelete(owner);
	}

	protected R3D_AutopilotComponent Pilot()
	{
		return R3D_AutopilotComponent.Cast(GetOwner().FindComponent(R3D_AutopilotComponent));
	}

	protected void UpdateOrbit()
	{
		m_fRadius = 0;
		m_vOrbit = vector.Zero;
		R3D_AutopilotComponent ap = Pilot();
		if (ap && ap.GetMode() == R3D_EAutopilotMode.ORBIT)
		{
			m_vOrbit = ap.SideOrbitCentre();
			m_fRadius = ap.SideOrbitRadius();
		}
	}

	protected void RequestOrbit(int seat, R3D_SideOperator op)
	{
		int result = MoveOrbit(op);
		Notify(seat, result);
		if (m_bTest)
			PrintFormat("R3DOP ORBIT seat=%1 result=%2 centre=%3 radius=%4", seat, result, op.m_vAim, m_fRadius);
	}

	protected int MoveOrbit(R3D_SideOperator op)
	{
		if (!op.m_bValid || !op.m_bAligned)
			return 2;
		IEntity aircraft = GetOwner();
		R3D_AutopilotComponent ap = Pilot();
		if (!ap || ap.GetMode() != R3D_EAutopilotMode.ORBIT)
			return 5;
		vector point = op.m_vAim;
		if (!R3D_PlannedFlight.InFlightBounds(point, ap.SideOrbitRadius()))
			return 6;
		R3D_PlannedFlight flight = R3D_PlannedFlight.Find(aircraft);
		if (flight && (flight.IsUnderWay() || flight.CountTasksLeft() > 0))
		{
			if (flight.MoveSideStation(point, op.m_iPlayer))
				return 3;
			return 4;
		}
		// Pilot opt-in is the current ORBIT mode. Never engage an autopilot
		// for a pilot in manual flight or change altitude, speed or radius.
		Vehicle vehicle = Vehicle.Cast(aircraft);
		if (!vehicle || !R3D_CrewAccess.IsFit(vehicle.GetPilot()))
			return 5;
		int id = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(vehicle.GetPilot());
		if (id <= 0)
			return 5;
		ap.EngageOrbit(point, ap.SideOrbitRadius(), false, ap.GetTargetAltitude(), ap.GetTargetSpeed());
		R3D_AirResupplySystem.NotifyPlayer(id, "Operator moved the orbit centre");
		return 7;
	}
}

// Only the owning player can send to this controller. The aircraft may be a server
// or pilot proxy. A stale packet for another seat cannot gain control of that seat.
modded class SCR_PlayerController
{
	protected ref R3D_CallLimit m_R3DStationRate;

	void R3D_SightInput(RplId station, int seat, int sequence, vector p, bool held, int code)
	{
		if (code == 0)
			Rpc(RpcAsk_R3DTrack, station, seat, sequence, p, held);
		else
			Rpc(RpcAsk_R3DStation, station, seat, sequence, p, held, code);
	}

	[RplRpc(RplChannel.Unreliable, RplRcver.Server)]
	protected void RpcAsk_R3DTrack(RplId id, int seat, int sequence, vector p, bool held)
	{
		R3D_ValidateSight(id, seat, sequence, p, held, 0);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_R3DStation(RplId id, int seat, int sequence, vector p, bool held, int code)
	{
		R3D_ValidateSight(id, seat, sequence, p, held, code);
	}

	protected void R3D_ValidateSight(RplId id, int seat, int sequence, vector p, bool held, int code)
	{
		if (!m_R3DStationRate)
			m_R3DStationRate = new R3D_CallLimit(18, 25);
		if (!m_R3DStationRate.TakeNow() || !GetControlledEntity())
			return;
		R3D_SideStationComponent station = R3D_SideStationComponent.Cast(Replication.FindItem(id));
		if (station && vector.DistanceSq(p, GetControlledEntity().GetOrigin()) < 400000000)
			station.Receive(GetControlledEntity(), seat, sequence, p, held, code);
	}
}
