//! Arma Reforger: the server's flight model for every R3D aircraft. Two presets, Advanced (default) and Light, and
//! single options a server owner can change. An option scales or limits what an aircraft has: one without propeller
//! torque, a g limit or blackout stays without. See docs/FLIGHT_MODEL.md.
//!
//! Lowest to highest: Advanced, the scenario's mission header (m_sR3DFlightModel), $profile:R3D/FlightModel.json, the
//! Game Master's choice (until the server restarts). The server works the values out and keeps them on the game mode,
//! which sends them to every machine, also to a player who joins later.

enum R3D_EFlightOption
{
	G_DAMAGE,			// times the damage past the g limit
	G_BREAKUP,			// 1: the airframe breaks far past the limit
	G_LIMIT,			// times the g limit, for the damage and its warning
	BLACKOUT,			// 1: high g takes the pilot's sight
	BLACKOUT_TOLERANCE,	// g more before it does
	BLACKOUT_TIME,		// times as long until it does
	PASS_OUT_SHORTEST,	// s passed out, -1: as the aircraft says
	PASS_OUT_LONGEST,
	WIND,				// times the steady wind on aircraft
	GUSTS,				// times the gusts
	PROP_TORQUE,		// times the propellers' turning effects
	LOAD_BALANCE,		// times the turning effect of an uneven load
	AIR_TEMPERATURE,	// times the difference from standard air
	COUNT
}

enum R3D_EFlightPreset
{
	ADVANCED,
	LIGHT
}

//! What the Game Master chose
enum R3D_EFlightChoice
{
	SERVER,		// as the server is set up
	ADVANCED,
	LIGHT
}

//! One option's name in the settings file, its value in both presets and its range
class R3D_FlightOption
{
	string m_sName;
	float m_fAdvanced;
	float m_fLight;
	float m_fMin;
	float m_fMax;

	void R3D_FlightOption(string name, float advanced, float light, float min, float max)
	{
		m_sName = name;
		m_fAdvanced = advanced;
		m_fLight = light;
		m_fMin = min;
		m_fMax = max;
	}

	float GetPresetValue(R3D_EFlightPreset preset)
	{
		if (preset == R3D_EFlightPreset.LIGHT)
			return m_fLight;
		return m_fAdvanced;
	}
}

class R3D_FlightModel
{
	static const string FOLDER = "$profile:R3D";
	static const string FILE = "$profile:R3D/FlightModel.json";
	static const float FADE = 3;	// s from none to all when wind, gusts, torque, load balance or air temperature change

	// after the options, in the same list
	static const int PRESET = R3D_EFlightOption.COUNT;
	static const int CHOICE = R3D_EFlightOption.COUNT + 1;

	protected static ref array<ref R3D_FlightOption> s_aOptions;	// made on first use, as the lists below
	protected static ref array<float> s_aDefault;
	protected static ref array<float> s_aFaded;
	protected static BaseWorld s_World;
	protected static float s_fAt = -1;		// world time of the last look, ms
	protected static bool s_bKnown;			// the server's values are here (before: Advanced)
	protected static string s_sShown;		// the text the player saw last
	protected static BaseWorld s_ShownWorld;	// and in which scenario

	// server
	protected static string s_sFilePreset;
	protected static ref array<float> s_aFile;	// -1: as the preset
	protected static R3D_EFlightChoice s_eChoice;

	//------------------------------------------------------------------------------------------------
	//! In the order of R3D_EFlightOption
	static array<ref R3D_FlightOption> GetOptions()
	{
		if (s_aOptions)
			return s_aOptions;
		s_aOptions = {};
		s_aOptions.Insert(new R3D_FlightOption("gDamage", 1, 0, 0, 2));
		s_aOptions.Insert(new R3D_FlightOption("gBreakup", 1, 0, 0, 1));
		s_aOptions.Insert(new R3D_FlightOption("gLimit", 1, 1, 1, 1.5));
		s_aOptions.Insert(new R3D_FlightOption("blackout", 1, 0, 0, 1));
		s_aOptions.Insert(new R3D_FlightOption("blackoutTolerance", 0, 0, 0, 4));
		s_aOptions.Insert(new R3D_FlightOption("blackoutTime", 1, 1, 0.5, 3));
		s_aOptions.Insert(new R3D_FlightOption("passOutShortest", -1, -1, 0, 20));
		s_aOptions.Insert(new R3D_FlightOption("passOutLongest", -1, -1, 0, 20));
		s_aOptions.Insert(new R3D_FlightOption("wind", 1, 0, 0, 1));
		s_aOptions.Insert(new R3D_FlightOption("gusts", 1, 0, 0, 1));
		s_aOptions.Insert(new R3D_FlightOption("propTorque", 1, 0, 0, 1));
		s_aOptions.Insert(new R3D_FlightOption("loadBalance", 1, 0, 0, 1));
		s_aOptions.Insert(new R3D_FlightOption("airTemperature", 1, 0, 0, 1));
		return s_aOptions;
	}

	//------------------------------------------------------------------------------------------------
	//! The values that count now, on every machine
	protected static array<float> GetValues()
	{
		if (GetGame())
		{
			SCR_BaseGameMode mode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
			if (mode)
			{
				array<float> values = mode.R3D_GetFlightModel();
				if (values && values.Count() == CHOICE + 1)
					return values;
			}
		}
		if (!s_aDefault)
			s_aDefault = MakePreset(R3D_EFlightPreset.ADVANCED);
		return s_aDefault;
	}

	//------------------------------------------------------------------------------------------------
	static float Get(R3D_EFlightOption option)
	{
		return GetValues()[option];
	}

	//------------------------------------------------------------------------------------------------
	//! The same, but a change comes in over FADE seconds, so an aircraft in the air gets no jolt
	static float GetFaded(R3D_EFlightOption option)
	{
		BaseWorld world = GetGame().GetWorld();
		if (!world)
			return Get(option);
		float now = world.GetWorldTime();
		if (now != s_fAt || world != s_World)
			Fade(world, now);
		return s_aFaded[option];
	}

	//------------------------------------------------------------------------------------------------
	//! Once a frame
	protected static void Fade(BaseWorld world, float now)
	{
		array<float> values = GetValues();
		bool known = values != s_aDefault;
		// a new world, or the server's values just arrived: no fading
		bool jump = !s_aFaded || world != s_World || now < s_fAt || (known && !s_bKnown);
		float step = (now - s_fAt) / 1000 / FADE;
		s_World = world;
		s_fAt = now;
		s_bKnown = known;
		if (!s_aFaded)
		{
			s_aFaded = {};
			s_aFaded.Resize(R3D_EFlightOption.COUNT);
		}
		for (int i = 0; i < R3D_EFlightOption.COUNT; i++)
		{
			if (jump)
				s_aFaded[i] = values[i];
			else
				s_aFaded[i] = s_aFaded[i] + Math.Clamp(values[i] - s_aFaded[i], -step, step);
		}
	}

	//------------------------------------------------------------------------------------------------
	static R3D_EFlightPreset GetPreset()
	{
		return Math.Round(GetValues()[PRESET]);
	}

	//------------------------------------------------------------------------------------------------
	static R3D_EFlightChoice GetChoice()
	{
		return Math.Round(GetValues()[CHOICE]);
	}

	//------------------------------------------------------------------------------------------------
	//! An option differs from its preset
	static bool IsAdjusted()
	{
		array<float> values = GetValues();
		R3D_EFlightPreset preset = GetPreset();
		foreach (int i, R3D_FlightOption option : GetOptions())
		{
			if (!float.AlmostEqual(values[i], option.GetPresetValue(preset)))
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! For players: "Advanced", "Light", "Light, adjusted"
	static string GetTitle()
	{
		string title = "Advanced";
		if (GetPreset() == R3D_EFlightPreset.LIGHT)
			title = "Light";
		if (IsAdjusted())
			title += ", adjusted";
		return title;
	}

	//------------------------------------------------------------------------------------------------
	//! This machine's player got the controls, or the values changed: one line on the screen when they fly with anything
	//! else than last time. Plain Advanced is the normal case and is only named after another one.
	static void TellPilot()
	{
		string title = GetTitle();
		if (s_sShown.IsEmpty() || s_ShownWorld != GetGame().GetWorld())
			s_sShown = "Advanced";
		s_ShownWorld = GetGame().GetWorld();
		if (title == s_sShown)
			return;
		s_sShown = title;
		SCR_HintManagerComponent.ShowCustomHint("Flight model: " + title, "", 6, true);
	}

	//------------------------------------------------------------------------------------------------
	//! Every machine: the values changed
	static void OnChanged()
	{
		if (System.IsConsoleApp())
			return;
		IEntity player = SCR_PlayerController.GetLocalControlledEntity();
		if (!player)
			return;
		IEntity vehicle = CompartmentAccessComponent.GetVehicleIn(player);
		if (!vehicle)
			return;
		ADM_AirplaneInput input = ADM_AirplaneInput.Cast(vehicle.FindComponent(ADM_AirplaneInput));
		if (input && input.IsControlActive())
			TellPilot();
	}

	//------------------------------------------------------------------------------------------------
	protected static array<float> MakePreset(R3D_EFlightPreset preset)
	{
		array<float> values = {};
		foreach (R3D_FlightOption option : GetOptions())
			values.Insert(option.GetPresetValue(preset));
		values.Insert(preset);
		values.Insert(R3D_EFlightChoice.SERVER);
		return values;
	}

	//------------------------------------------------------------------------------------------------
	//! "" or anything unknown: false, preset stays as it was
	protected static bool ReadPreset(string text, string from, inout R3D_EFlightPreset preset)
	{
		text.TrimInPlace();
		text.ToLower();
		if (text.IsEmpty())
			return false;
		if (text == "light")
			preset = R3D_EFlightPreset.LIGHT;
		else if (text == "advanced")
			preset = R3D_EFlightPreset.ADVANCED;
		else
		{
			Print(string.Format("R3D_FlightModel: '%1' in %2 is not a flight model (Advanced or Light)", text, from), LogLevel.WARNING);
			return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Server, at each game start
	static void Start(notnull SCR_BaseGameMode mode)
	{
		s_eChoice = R3D_EFlightChoice.SERVER;
		LoadFile();
		Apply(mode);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: the Game Master's choice, or a mission script's. SERVER goes back to the server's own settings
	static void Choose(R3D_EFlightChoice choice)
	{
		if (!Replication.IsServer() || choice == s_eChoice)
			return;
		s_eChoice = choice;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	//! Server, for mission scripts and tests: one option from now on, as if it stood in the settings file. -1: as the preset
	static void SetOption(R3D_EFlightOption option, float value)
	{
		if (!Replication.IsServer() || option < 0 || option >= R3D_EFlightOption.COUNT)
			return;
		if (!s_aFile)
			ClearFile();
		s_aFile[option] = Limit(option, value);
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected static void Refresh()
	{
		SCR_BaseGameMode mode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (mode)
			Apply(mode);
	}

	//------------------------------------------------------------------------------------------------
	protected static void Apply(notnull SCR_BaseGameMode mode)
	{
		R3D_EFlightPreset preset = R3D_EFlightPreset.ADVANCED;
		string from = "default";
		if (s_eChoice == R3D_EFlightChoice.SERVER)
		{
			SCR_MissionHeader header = SCR_MissionHeader.Cast(GetGame().GetMissionHeader());
			if (header && ReadPreset(header.m_sR3DFlightModel, "the mission header", preset))
				from = "mission header";
			if (ReadPreset(s_sFilePreset, FILE, preset))
				from = "settings file";
		}
		else
		{
			from = "Game Master";
			if (s_eChoice == R3D_EFlightChoice.LIGHT)
				preset = R3D_EFlightPreset.LIGHT;
		}
		array<float> values = MakePreset(preset);
		values[CHOICE] = s_eChoice;
		if (s_eChoice == R3D_EFlightChoice.SERVER && s_aFile)
		{
			foreach (int i, float value : s_aFile)
			{
				if (value >= 0)
					values[i] = value;
			}
		}
		mode.R3D_SetFlightModel(values);
		Print(string.Format("R3D_FlightModel: %1 (%2)%3", GetTitle(), from, Describe(values, preset)), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	//! ", wind 0.5" for every option that differs from the preset
	protected static string Describe(notnull array<float> values, R3D_EFlightPreset preset)
	{
		string text;
		foreach (int i, R3D_FlightOption option : GetOptions())
		{
			if (!float.AlmostEqual(values[i], option.GetPresetValue(preset)))
				text += string.Format(", %1 %2", option.m_sName, values[i]);
		}
		return text;
	}

	//------------------------------------------------------------------------------------------------
	protected static float Limit(R3D_EFlightOption option, float value)
	{
		if (value < 0)
			return -1;
		R3D_FlightOption o = GetOptions()[option];
		return Math.Clamp(value, o.m_fMin, o.m_fMax);
	}

	//------------------------------------------------------------------------------------------------
	protected static void ClearFile()
	{
		s_sFilePreset = "";
		s_aFile = {};
		for (int i = 0; i < R3D_EFlightOption.COUNT; i++)
			s_aFile.Insert(-1);
	}

	//------------------------------------------------------------------------------------------------
	protected static void LoadFile()
	{
		ClearFile();
		if (!FileIO.FileExists(FILE))
		{
			WriteFile();
			return;
		}
		JsonLoadContext ctx = new JsonLoadContext();
		if (!ctx.LoadFromFile(FILE))
		{
			Print("R3D_FlightModel: cannot read " + FILE + ", it is left out", LogLevel.WARNING);
			return;
		}
		// a value left out of the file is as the preset
		ctx.ReadValue("preset", s_sFilePreset);
		foreach (int i, R3D_FlightOption option : GetOptions())
		{
			float value = -1;
			if (ctx.ReadValue(option.m_sName, value))
				s_aFile[i] = Limit(i, value);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected static void WriteFile()
	{
		FileIO.MakeDirectory(FOLDER);
		PrettyJsonSaveContext ctx = new PrettyJsonSaveContext();
		bool ok = ctx.WriteValue("preset", s_sFilePreset);
		foreach (int i, R3D_FlightOption option : GetOptions())
			ok = ctx.WriteValue(option.m_sName, s_aFile[i]) && ok;
		if (!ok || !ctx.SaveToFile(FILE))
			Print("R3D_FlightModel: cannot write " + FILE, LogLevel.WARNING);
	}
}

modded class SCR_MissionHeader
{
	[Attribute("", UIWidgets.ComboBox, "R3D aircraft: the flight model of this scenario. Empty: Advanced. The server's own settings file and the Game Master come before it", enums: { ParamEnum("As the server says", ""), ParamEnum("Advanced", "Advanced"), ParamEnum("Light", "Light") })]
	string m_sR3DFlightModel;
}

modded class SCR_BaseGameMode
{
	[RplProp(onRplName: "R3D_OnFlightModel")]
	protected ref array<float> m_aR3DFlightModel = {};	// empty until the server has worked them out

	array<float> R3D_GetFlightModel()
	{
		return m_aR3DFlightModel;
	}

	//! Server
	void R3D_SetFlightModel(notnull array<float> values)
	{
		m_aR3DFlightModel.Copy(values);
		Replication.BumpMe();
		R3D_OnFlightModel();
	}

	protected void R3D_OnFlightModel()
	{
		R3D_FlightModel.OnChanged();
	}

	protected override void OnGameStart()
	{
		// first, so a mission script can change it from its own game start
		if (Replication.IsServer())
			R3D_FlightModel.Start(this);
		super.OnGameStart();
	}
}

//! Game Master: the flight model in the game settings. Listed in Prefabs/Editor/Modes/EditorModeEdit.et; the entries there are
//! in the order of R3D_EFlightChoice
[BaseContainerProps(), SCR_BaseEditorAttributeCustomTitle()]
class R3D_FlightModelEditorAttribute : SCR_BaseFloatValueHolderEditorAttribute
{
	override SCR_BaseEditorAttributeVar ReadVariable(Managed item, SCR_AttributesManagerEditorComponent manager)
	{
		if (!IsGameMode(item))
			return null;
		return SCR_BaseEditorAttributeVar.CreateInt(R3D_FlightModel.GetChoice());
	}

	//! On the server
	override void WriteVariable(Managed item, SCR_BaseEditorAttributeVar var, SCR_AttributesManagerEditorComponent manager, int playerID)
	{
		if (var && IsGameMode(item))
			R3D_FlightModel.Choose(Math.ClampInt(var.GetInt(), R3D_EFlightChoice.SERVER, R3D_EFlightChoice.LIGHT));
	}
}
