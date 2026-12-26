//------------------------------------------------------------------------------------------------
//! Navigation computer of an aircraft (Arma Reforger mod R3D Core): alignment, present position, destinations and
//! steering, shown as eight lines of text on an MFD screen (R3D_MFDComponent) through the fields {INS_1} .. {INS_8}.
//!
//! Controls are vehicle signals, set on the server by R3D_INSKeyAction (replicated by the airplane controller):
//!   INSMode  0 OFF, 1 FAST, 2 NORM, 3 NAV    (mode knob)
//!   INSPage  0 POS, 1 INS, 2 DEST, 3 STR, 4 MSN   (page knob)
//!   INSDest  selected destination, an index into GetDestinations()
//! FAST and NORM align while the aircraft stands still with power on; the server decides when the alignment is done
//! and stores the home point there. MRK stores the present position as the MARK destination. Destinations: HOME,
//! MARK (once set), up to three typed waypoints WPT1..WPT3 and the world's airfields (R3D_Airfields). Positions are map
//! grids: x and z in tens of metres. The keypad types eight digits into the scratchpad (bottom line); USE stores them as
//! the next waypoint and selects it, CLR takes back the last digit. The scratchpad is kept by the server.
//! A dot splits a short grid ("61.280" = 0061 0280). One or two digits and USE make that destination number the active
//! steerpoint, as does the STR knob. Messages (WPT1 STORED, ENTRY ERROR) stand on the status line until FACK.
//! The text is built on each machine from replicated state; nothing runs on a dedicated server but the alignment.
[ComponentEditorProps(category: "R3D/Aircraft", description: "Navigation computer: alignment, present position, destinations and steering as MFD text {INS_1}..{INS_8}")]
class R3D_INSComponentClass : R3D_AircraftFrameComponentClass
{
}

enum R3D_EINSMode
{
	OFF,
	FAST,
	NORM,
	NAV
}

enum R3D_EINSPage
{
	POS,
	INS,
	DEST,
	STR,
	MSN
}

class R3D_INSComponent : R3D_AircraftFrameComponent
{
	static const string SIG_MODE = "INSMode";
	static const string SIG_PAGE = "INSPage";
	static const string SIG_DEST = "INSDest";
	static const string SIG_STEER = "INSSteer";	// active steerpoint: STR page and the MSN mark
	static const int MODES = 4;
	static const int PAGES = 5;
	static const int LINES = 8;
	static const int PAD = 8;	// digits of a grid
	static const int WPTS = 3;	// typed waypoints kept
	static const int MSN_ROWS = 3;	// destinations on one MSN page, next to the side keys L1..L3

	[Attribute("60", UIWidgets.EditBox, "Alignment time in FAST, seconds")]
	protected float m_fFastAlign;

	[Attribute("180", UIWidgets.EditBox, "Alignment time in NORM (and in NAV before an alignment), seconds")]
	protected float m_fNormAlign;

	[Attribute("1", UIWidgets.EditBox, "Alignment holds above this ground speed, m/s")]
	protected float m_fStillSpeed;

	[Attribute("1", UIWidgets.CheckBox, "Airfields of the world are destinations")]
	protected bool m_bAirfields;

	[RplProp()]
	protected bool m_bAligned;
	[RplProp()]
	protected bool m_bHome;
	[RplProp()]
	protected vector m_vHome;
	[RplProp()]
	protected bool m_bMark;
	[RplProp()]
	protected vector m_vMark;
	[RplProp()]
	protected string m_sPad;	// digits typed so far
	[RplProp()]
	protected string m_sMsg;	// message on the status line until FACK
	[RplProp()]
	protected vector m_vWpt0;
	[RplProp()]
	protected vector m_vWpt1;
	[RplProp()]
	protected vector m_vWpt2;
	[RplProp()]
	protected int m_iWpts;	// waypoints stored, 0..WPTS
	[RplProp()]
	protected int m_iWptNext;	// slot the next one goes to

	protected ref R3D_AircraftFlightData m_Data;
	protected int m_iLastMode = -1;
	protected float m_fAlign;	// 0..1 on this machine (the server's decides)
	protected bool m_bMoving;
	protected float m_fAlignTime = -1;	// seconds of the alignment under way (FAST or NORM; NAV keeps the last one)
	protected ref array<string> m_aLines = {};
	protected float m_fBuilt = -1;	// m_fTime of the last BuildLines
	protected float m_fTime;
	protected ref array<string> m_aDestNames = {};
	protected ref array<vector> m_aDestPos = {};

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		SetEventMask(owner, EntityEvent.FRAME);
		m_aLines.Resize(LINES);
	}

	//------------------------------------------------------------------------------------------------
	protected R3D_AircraftFlightData Data()
	{
		if (!m_Data)
			m_Data = new R3D_AircraftFlightData(GetOwner());
		return m_Data;
	}

	//! A control signal: the value the controller replicates (a server's own copy decays while a player flies), else the signal
	protected int Sig(string name, int count)
	{
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(GetOwner());
		if (controller)
		{
			float given = controller.GetSetSignal(name, -1);
			if (given >= 0)
				return Math.Clamp(Math.Round(given), 0, count - 1);
		}
		SignalsManagerComponent s = Data().GetSignals();
		if (!s)
			return 0;
		int i = s.FindSignal(name);
		if (i == -1)
			return 0;
		return Math.Clamp(Math.Round(s.GetSignalValue(i)), 0, count - 1);
	}

	int GetMode()
	{
		return Sig(SIG_MODE, MODES);
	}

	int GetPage()
	{
		return Sig(SIG_PAGE, PAGES);
	}

	//! Selected destination, kept inside the list
	int GetDest()
	{
		Destinations();
		int n = m_aDestNames.Count();
		if (n == 0)
			return -1;
		return Sig(SIG_DEST, 31) % n;
	}

	//! Active steerpoint, kept inside the list
	int GetSteer()
	{
		Destinations();
		int n = m_aDestNames.Count();
		if (n == 0)
			return -1;
		return Sig(SIG_STEER, 31) % n;
	}

	string GetMsg()
	{
		return m_sMsg;
	}

	int GetDestCount()
	{
		Destinations();
		return m_aDestNames.Count();
	}

	bool IsAligned()
	{
		return m_bAligned;
	}

	//! Navigation solution available: aligned, mode NAV, power on
	bool IsNav()
	{
		return m_bAligned && GetMode() == R3D_EINSMode.NAV && Data().HasPower();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: MRK key, stores the present position
	void ServerMark()
	{
		if (!Replication.IsServer() || !IsNav())
			return;
		m_vMark = GetOwner().GetOrigin();
		if (!m_bMark)
		{
			int at = 0;
			if (m_bHome)
				at = 1;
			ShiftAfterInsert(at);
		}
		m_bMark = true;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	string GetPad()
	{
		return m_sPad;
	}

	//! The keypad can take another digit: eight without a dot, four after it
	bool PadRoom()
	{
		int dot = m_sPad.IndexOf(".");
		if (dot < 0)
			return m_sPad.Length() < PAD;
		return m_sPad.Length() - dot - 1 < 4;
	}

	//! A dot may follow one to four digits, once
	bool DotFits()
	{
		int n = m_sPad.Length();
		return n >= 1 && n <= 4 && m_sPad.IndexOf(".") < 0;
	}

	//! Server: a keypad digit into the scratchpad
	void ServerDigit(int digit)
	{
		if (!Replication.IsServer() || !PadRoom() || digit < 0 || digit > 9)
			return;
		m_sPad = m_sPad + digit.ToString();
		Replication.BumpMe();
	}

	//! Server: CLR, takes back the last digit
	void ServerClear()
	{
		int n = m_sPad.Length();
		if (!Replication.IsServer() || n == 0)
			return;
		m_sPad = m_sPad.Substring(0, n - 1);
		Replication.BumpMe();
	}

	//! Server: the dot key
	void ServerDot()
	{
		if (!Replication.IsServer() || !DotFits())
			return;
		m_sPad = m_sPad + ".";
		Replication.BumpMe();
	}

	//! Server: FACK, clears the message
	void ServerFack()
	{
		if (!Replication.IsServer() || m_sMsg.IsEmpty())
			return;
		m_sMsg = "";
		Replication.BumpMe();
	}

	//! Server: USE. A grid (eight digits, or two parts split by a dot) becomes the next waypoint and the steerpoint;
	//! one or two digits pick that destination number as the steerpoint. Sets the signals itself.
	void ServerUse(ADM_AirplaneControllerComponent controller)
	{
		if (!Replication.IsServer() || !controller || m_sPad.IsEmpty())
			return;
		string pad = m_sPad;
		m_sPad = "";
		int dot = pad.IndexOf(".");
		string east = "";
		string north = "";
		if (dot >= 0)
		{
			east = pad.Substring(0, dot);
			north = pad.Substring(dot + 1, pad.Length() - dot - 1);
		}
		else if (pad.Length() == PAD)
		{
			east = pad.Substring(0, 4);
			north = pad.Substring(4, 4);
		}
		else if (pad.Length() <= 2)
		{
			int number = pad.ToInt();
			Destinations();
			if (number < 1 || number > m_aDestNames.Count())
			{
				m_sMsg = "NO DEST " + pad;
			}
			else
			{
				controller.Rpc_Server_SetSignalValue(SIG_STEER, number - 1);
				controller.Rpc_Server_SetSignalValue(SIG_DEST, number - 1);
				m_sMsg = "STR " + pad + " " + m_aDestNames[number - 1];
			}
			Replication.BumpMe();
			return;
		}
		if (east.IsEmpty() || north.IsEmpty() || east.Length() > 4 || north.Length() > 4)
		{
			m_sMsg = "ENTRY ERROR";
			Replication.BumpMe();
			return;
		}
		float x = east.ToInt() * 10 + 5;
		float z = north.ToInt() * 10 + 5;
		vector p = Vector(x, GetOwner().GetWorld().GetSurfaceY(x, z), z);
		int slot = m_iWptNext;
		if (slot == 0)
			m_vWpt0 = p;
		else if (slot == 1)
			m_vWpt1 = p;
		else
			m_vWpt2 = p;
		int next = slot + 1;
		if (next >= WPTS)
			next = 0;
		m_iWptNext = next;
		m_iWpts = Math.Min(m_iWpts + 1, WPTS);
		m_sMsg = "WPT" + (slot + 1).ToString() + " STORED";
		Replication.BumpMe();
		Destinations();
		int index = WptIndex(slot);
		controller.Rpc_Server_SetSignalValue(SIG_STEER, index);
		controller.Rpc_Server_SetSignalValue(SIG_DEST, index);
	}

	//! Server: a destination goes in at index at; the selected destination and steerpoint keep pointing at the same entry
	protected void ShiftAfterInsert(int at)
	{
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(GetOwner());
		if (!controller)
			return;
		Destinations();
		if (m_aDestNames.IsEmpty())
			return;
		float dest = controller.GetSetSignal(SIG_DEST, -1);
		if (dest >= at)
			controller.Rpc_Server_SetSignalValue(SIG_DEST, dest + 1);
		float steer = controller.GetSetSignal(SIG_STEER, -1);
		if (steer >= at)
			controller.Rpc_Server_SetSignalValue(SIG_STEER, steer + 1);
	}

	//! Index of waypoint slot in the destinations
	protected int WptIndex(int slot)
	{
		int i = slot;
		if (m_bHome)
			i++;
		if (m_bMark)
			i++;
		return i;
	}

	protected vector WptPos(int slot)
	{
		if (slot == 0)
			return m_vWpt0;
		if (slot == 1)
			return m_vWpt1;
		return m_vWpt2;
	}

	//! The destination next to side key L1..L3 on the MSN page, -1 if none
	int MsnDest(int row)
	{
		Destinations();
		int first = MsnFirst();
		int i = first + row;
		if (row < 0 || row >= MSN_ROWS || i >= m_aDestNames.Count())
			return -1;
		return i;
	}

	string DestName(int i)
	{
		if (!m_aDestNames.IsIndexValid(i))
			return "";
		return m_aDestNames[i];
	}

	//! First destination shown on the MSN page: the group of three that holds the selected one
	protected int MsnFirst()
	{
		int dest = GetSteer();
		if (dest < 0)
			return 0;
		int group = dest / MSN_ROWS;
		return group * MSN_ROWS;
	}

	//! Bottom line: the scratchpad, "1234 56__"
	protected string PadLine()
	{
		if (m_sPad.IsEmpty())
			return "[         ]";
		if (m_sPad.IndexOf(".") >= 0)
			return "[" + m_sPad + "]";
		string t = "";
		for (int i = 0; i < PAD; i++)
		{
			if (i == 4)
				t = t + " ";
			if (i < m_sPad.Length())
				t = t + m_sPad.Substring(i, 1);
			else
				t = t + "_";
		}
		return "[" + t + "]";
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_fTime += timeSlice;
		int mode = GetMode();
		bool power = Data().HasPower();
		m_iLastMode = mode;
		if (mode == R3D_EINSMode.OFF)
		{
			// knob to OFF: the alignment is lost (home and mark stay)
			m_fAlign = 0;
			if (m_bAligned && Replication.IsServer())
			{
				m_bAligned = false;
				Replication.BumpMe();
			}
			return;
		}
		if (!power)
			return;
		if (m_bAligned)
		{
			m_fAlign = 1;
			return;
		}
		m_bMoving = Data().GetVelocity().Length() > m_fStillSpeed;
		if (m_bMoving)
			return;
		float time = AlignTime(mode);
		m_fAlign = Math.Min(m_fAlign + timeSlice / Math.Max(time, 1), 1);
		if (m_fAlign >= 1 && Replication.IsServer())
		{
			m_bAligned = true;
			if (!m_bHome)
				ShiftAfterInsert(0);
			m_bHome = true;
			m_vHome = owner.GetOrigin();
			Replication.BumpMe();
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Destination names and places: HOME, MARK, then the world's airfields by name
	protected void Destinations()
	{
		m_aDestNames.Clear();
		m_aDestPos.Clear();
		if (m_bHome)
		{
			m_aDestNames.Insert("HOME");
			m_aDestPos.Insert(m_vHome);
		}
		if (m_bMark)
		{
			m_aDestNames.Insert("MARK");
			m_aDestPos.Insert(m_vMark);
		}
		for (int w = 0; w < m_iWpts; w++)
		{
			m_aDestNames.Insert("WPT" + (w + 1).ToString());
			m_aDestPos.Insert(WptPos(w));
		}
		if (!m_bAirfields)
			return;
		array<ref R3D_AirfieldData> all = R3D_Airfields.GetAll();
		if (!all)
			return;
		foreach (R3D_AirfieldData a : all)
		{
			if (!a || !a.m_aRunways || a.m_aRunways.IsEmpty())
				continue;
			R3D_AirfieldRunway r = a.m_aRunways[0];
			string name = a.m_sName;
			name.ToUpper();
			m_aDestNames.Insert(name);
			m_aDestPos.Insert(r.GetPoint(r.m_fLength * 0.5));
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Map grid of a world position: x and z in tens of metres, "0610 2606"
	static string Grid(vector p)
	{
		return R3D_AircraftFlightData.Pad(Math.Floor(p[0] / 10), 4) + " " + R3D_AircraftFlightData.Pad(Math.Floor(p[2] / 10), 4);
	}

	//! Bearing from a to b, degrees 0..359 (z is north)
	static int Bearing(vector a, vector b)
	{
		float deg = Math.Atan2(b[0] - a[0], b[2] - a[2]) * Math.RAD2DEG;
		int r = Math.Round(Math.Mod(deg + 360, 360));
		return r % 360;
	}

	static string Pad3(int v)
	{
		return R3D_AircraftFlightData.Pad(v, 3);
	}

	//! "12.3 KM", or metres under 1 km
	static string Dist(float m)
	{
		if (m < 1000)
			return Math.Round(m).ToString() + " M";
		return (m / 1000).ToString(-1, 1) + " KM";
	}

	static string MinSec(float s)
	{
		int t = Math.Round(s);
		return R3D_AircraftFlightData.Pad(t / 60, 2) + ":" + R3D_AircraftFlightData.Pad(t % 60, 2);
	}

	//------------------------------------------------------------------------------------------------
	//! Text of a field INS_1 .. INS_8 (R3D_AircraftFlightData passes every field starting with INS_)
	string Field(string f)
	{
		if (m_fBuilt != m_fTime)
		{
			m_fBuilt = m_fTime;
			BuildLines();
		}
		int i = f.Substring(4, f.Length() - 4).ToInt() - 1;
		if (!m_aLines.IsIndexValid(i))
			return "";
		return m_aLines[i];
	}

	protected void Put(int line, string text)
	{
		if (m_aLines.IsIndexValid(line))
			m_aLines[line] = text;
	}

	protected string ModeName(int mode)
	{
		switch (mode)
		{
			case R3D_EINSMode.FAST: return "FAST";
			case R3D_EINSMode.NORM: return "NORM";
			case R3D_EINSMode.NAV: return "NAV";
		}
		return "OFF";
	}

	//! Alignment time for this mode: FAST or NORM, NAV goes on at the rate of the last of them (NORM if none)
	protected float AlignTime(int mode)
	{
		if (mode == R3D_EINSMode.FAST)
			m_fAlignTime = m_fFastAlign;
		else if (mode == R3D_EINSMode.NORM || m_fAlignTime < 0)
			m_fAlignTime = m_fNormAlign;
		return m_fAlignTime;
	}

	//! One status line: what the computer is doing
	protected string Status()
	{
		int mode = GetMode();
		if (IsNav())
			return "NAV";
		if (m_bAligned)
			return "ALIGNED  SET NAV";
		if (m_bMoving)
			return "ALIGN HOLD  MOVING";
		float time = AlignTime(mode);
		string s = "ALIGN " + MinSec((1 - m_fAlign) * time);
		if (mode == R3D_EINSMode.NAV)
			s = s + "  NOT RDY";
		return s;
	}

	protected void BuildLines()
	{
		for (int c = 0; c < LINES; c++)
			m_aLines[c] = "";
		int mode = GetMode();
		if (mode == R3D_EINSMode.OFF || !Data().HasPower())
			return;
		Destinations();
		bool nav = IsNav();
		vector here = GetOwner().GetOrigin();
		int dest = GetDest();
		int steer = GetSteer();
		int page = GetPage();
		string none = "---- ----";
		bool okV;
		int alt = Math.Round(Data().FieldValue("ALT", okV));
		int gs = Math.Round(Data().FieldValue("GS", okV));
		float gsMs = Data().GetVelocity().Length();
		int hdg = Math.Round(Data().FieldValue("HDG", okV));
		hdg = hdg % 360;

		if (page == R3D_EINSPage.POS)
		{
			Put(0, "PRESENT POSITION");
			if (nav)
			{
				Put(1, "GRID  " + Grid(here));
				Put(2, "ALT   " + alt.ToString() + " FT");
				Put(3, "HDG   " + Pad3(hdg) + "   GS " + gs.ToString());
			}
			else
			{
				Put(1, "GRID  " + none);
			}
			Put(5, "TIME  " + Data().Field("TIME", -1));
		}
		else if (page == R3D_EINSPage.INS)
		{
			Put(0, "INS STATUS");
			Put(1, "MODE  " + ModeName(mode));
			if (m_bAligned)
				Put(2, "ALIGN DONE");
			else
				Put(2, "ALIGN " + Math.Round(m_fAlign * 100).ToString() + " PCT");
			if (m_bHome)
				Put(3, "HOME  " + Grid(m_vHome));
			if (m_bMark)
				Put(4, "MARK  " + Grid(m_vMark));
		}
		else if (page == R3D_EINSPage.DEST)
		{
			if (dest < 0)
			{
				Put(0, "DEST  NONE");
			}
			else
			{
				Put(0, "DEST  " + (dest + 1).ToString() + "/" + m_aDestNames.Count().ToString());
				Put(1, m_aDestNames[dest]);
				Put(2, "GRID  " + Grid(m_aDestPos[dest]));
				if (nav)
					Put(3, "BRG " + Pad3(Bearing(here, m_aDestPos[dest])) + "  " + Dist(vector.DistanceXZ(here, m_aDestPos[dest])));
			}
			Put(5, "<PREV          NEXT>");
		}
		else if (page == R3D_EINSPage.STR)
		{
			if (steer < 0)
			{
				Put(0, "STEER  NO DEST");
			}
			else
			{
				Put(0, "STEER  " + m_aDestNames[steer]);
				if (nav)
				{
					float d = vector.DistanceXZ(here, m_aDestPos[steer]);
					int brg = Bearing(here, m_aDestPos[steer]);
					Put(1, "BRG   " + Pad3(brg));
					Put(2, "DIST  " + Dist(d));
					if (gsMs > 5)
						Put(3, "TTG   " + MinSec(d / gsMs));
					else
						Put(3, "TTG   --:--");
					int err = brg - hdg;
					if (err > 180)
						err -= 360;
					if (err < -180)
						err += 360;
					if (err >= 0)
						Put(4, "TURN  R " + Pad3(err));
					else
						Put(4, "TURN  L " + Pad3(-err));
				}
				else
				{
					Put(1, "BRG   ---");
					Put(2, "DIST  ----");
				}
			}
		}
		else if (page == R3D_EINSPage.MSN)
		{
			// three destinations next to the side keys L1..L3 (lines 1, 3, 5), each with its grid below
			int n = m_aDestNames.Count();
			int first = MsnFirst();
			if (n == 0)
				Put(0, "NO DESTINATIONS");
			for (int k = 0; k < MSN_ROWS && first + k < n; k++)
			{
				string mark = "  ";
				if (first + k == steer)
					mark = "> ";
				Put(2 * k, mark + (first + k + 1).ToString() + " " + m_aDestNames[first + k]);
				Put(2 * k + 1, "     " + Grid(m_aDestPos[first + k]));
			}
		}
		if (m_sMsg.IsEmpty())
			Put(6, Status());
		else
			Put(6, m_sMsg);
		Put(7, PadLine());
	}
}
