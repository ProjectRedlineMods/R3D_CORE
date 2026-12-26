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
//! MARK (once set) and the world's airfields (R3D_Airfields). Positions are map grids: x and z in tens of metres.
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
	static const int MODES = 4;
	static const int PAGES = 5;
	static const int LINES = 8;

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

	protected int Sig(string name, int count)
	{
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
		m_bMark = true;
		Replication.BumpMe();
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
			if (dest < 0)
			{
				Put(0, "STEER  NO DEST");
			}
			else
			{
				Put(0, "STEER  " + m_aDestNames[dest]);
				if (nav)
				{
					float d = vector.DistanceXZ(here, m_aDestPos[dest]);
					int brg = Bearing(here, m_aDestPos[dest]);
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
			Put(0, "DESTINATIONS");
			int n = m_aDestNames.Count();
			int first = 0;
			if (dest > 4)
				first = dest - 4;
			for (int k = 0; k < 5 && first + k < n; k++)
			{
				string mark = "  ";
				if (first + k == dest)
					mark = "> ";
				Put(1 + k, mark + (first + k + 1).ToString() + " " + m_aDestNames[first + k]);
			}
		}
		Put(6, Status());
		Put(7, "[                ]");
	}
}
