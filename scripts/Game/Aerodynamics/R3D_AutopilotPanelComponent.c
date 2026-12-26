//! Arma Reforger: lets the crew fly with the aircraft's autopilot (R3D_AutopilotComponent) from cockpit controls: it holds a
//! heading, an altitude and the speed it had when switched on. Heading and altitude can be turned while it flies or before;
//! what was not set before is taken from how the aircraft flies when it is switched on.
//! Moving the stick, pedals or throttle hands the aircraft back to the pilot (R3D_AutopilotComponent.PilotTookOver).
//! The server decides; the selected values are replicated for the displays.
//! Text fields: {AP} "ON" or "OFF", {APHDG} 000-359, {APALT} ft, {APSPD} kt (empty while off)
//! Local signals for knobs that turn: APHeading (degrees), APAltitude (ft), AutopilotOn (0, 1)
[ComponentEditorProps(category: "R3D/Aircraft", description: "Cockpit controls and displays for the autopilot")]
class R3D_AutopilotPanelComponentClass : R3D_MFDTextComponentClass
{
}

enum R3D_EAutopilotCommand
{
	ENGAGE,			//!< on or off
	HEADING,		//!< turn the selected heading by m_fStep degrees
	ALTITUDE,		//!< turn the selected altitude by m_fStep feet
	HOLD_HEADING,	//!< select the heading it has now
	HOLD_ALTITUDE	//!< select the altitude it has now
}

class R3D_AutopilotPanelComponent : R3D_MFDTextComponent
{
	[Attribute("100", UIWidgets.EditBox, "Lowest height above the ground at which it can be switched on, m")]
	protected float m_fMinHeight;

	[Attribute("40", UIWidgets.EditBox, "Steepest bank at which it can be switched on, degrees")]
	protected float m_fMaxBank;

	[Attribute("200", UIWidgets.EditBox, "Slowest speed at which it can be switched on, km/h")]
	protected float m_fMinSpeed;

	[Attribute("30000", UIWidgets.EditBox, "Highest altitude that can be selected, ft")]
	protected float m_fMaxAltitude;

	static const float FT = 0.3048;

	[RplProp()]
	protected int m_iHeading;		// degrees, 0..359
	[RplProp()]
	protected int m_iAltitude = 1000;	// ft above sea level
	[RplProp()]
	protected int m_iSpeed;			// kt, 0 while off

	// server: set by the crew since it was last on
	protected bool m_bHeadingSet;
	protected bool m_bAltitudeSet;

	static const int FOLLOW_MS = 500;

	protected R3D_AutopilotComponent m_Autopilot;
	protected SignalsManagerComponent m_Signals;
	protected int m_iHeadingSignal = -1;
	protected int m_iAltitudeSignal = -1;
	protected int m_iOnSignal = -1;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!GetGame().InPlayMode())
			return;
		m_Autopilot = R3D_AutopilotComponent.Cast(owner.FindComponent(R3D_AutopilotComponent));
		if (m_Autopilot && Replication.IsServer())
			GetGame().GetCallqueue().CallLater(Follow, FOLLOW_MS, true);
		if (System.IsConsoleApp())
			return;
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		if (!m_Signals)
			return;
		m_iHeadingSignal = m_Signals.AddOrFindSignal("APHeading");
		m_iAltitudeSignal = m_Signals.AddOrFindSignal("APAltitude");
		m_iOnSignal = m_Signals.AddOrFindSignal("AutopilotOn");
		GetGame().GetCallqueue().CallLater(SetSignals, 100, true);
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(SetSignals);
			GetGame().GetCallqueue().Remove(Follow);
		}
		super.OnDelete(owner);
	}

	//! Server, on every switch-off: the next hold starts from the way it flies then
	void ForgetPresets()
	{
		m_bHeadingSet = false;
		m_bAltitudeSet = false;
	}

	//! Server: a hold commanded by a script (a start in the air, the end of a takeoff) shows on the panel too
	protected void Follow()
	{
		if (IsOn())
		{
			// flown by a script or the crew: what was chosen while it was off is used up
			m_bHeadingSet = false;
			m_bAltitudeSet = false;
		}
		if (m_Autopilot.GetMode() != R3D_EAutopilotMode.HOLD)
			return;
		int heading = Wrap(Math.Round(m_Autopilot.GetHoldHeading()));
		int altitude = Math.Round(m_Autopilot.GetTargetAltitude() / FT);
		int speed = Math.Round(m_Autopilot.GetTargetSpeed() / 1.852);
		if (heading == m_iHeading && altitude == m_iAltitude && speed == m_iSpeed)
			return;
		m_iHeading = heading;
		m_iAltitude = altitude;
		m_iSpeed = speed;
		Replication.BumpMe();
	}

	protected void SetSignals()
	{
		m_Signals.SetSignalValue(m_iHeadingSignal, m_iHeading);
		m_Signals.SetSignalValue(m_iAltitudeSignal, m_iAltitude);
		m_Signals.SetSignalValue(m_iOnSignal, IsOn());
	}

	//------------------------------------------------------------------------------------------------
	bool IsOn()
	{
		return m_Autopilot && m_Autopilot.IsEngaged();
	}

	int GetSelectedHeading()
	{
		return m_iHeading;
	}

	//! ft
	int GetSelectedAltitude()
	{
		return m_iAltitude;
	}

	protected int HeadingNow()
	{
		vector nose = GetOwner().GetTransformAxis(2);
		return Wrap(Math.Round(Math.Atan2(nose[0], nose[2]) * Math.RAD2DEG));
	}

	protected int AltitudeNow()
	{
		return Math.Round(GetOwner().GetOrigin()[1] / FT / 100) * 100;
	}

	protected static int Wrap(int degrees)
	{
		degrees = degrees % 360;
		if (degrees < 0)
			degrees += 360;
		return degrees;
	}

	//! Why the crew cannot switch it on now, "" when they can
	string WhyNotEngage()
	{
		IEntity owner = GetOwner();
		Physics ph = owner.GetPhysics();
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(owner);
		if (!m_Autopilot || !ph || !controller)
			return "#R3D-UI_NotAvailable";
		if (!controller.GetPowerStatus())
			return "No power";
		if (!controller.IsAnyEngineOn())
			return "Engines off";
		vector pos = owner.GetOrigin();
		if (pos[1] - Math.Max(owner.GetWorld().GetSurfaceY(pos[0], pos[2]), 0) < m_fMinHeight)
			return "Too low";
		if (m_Autopilot.GetFlownSpeed() < m_fMinSpeed)
			return "Too slow";
		float bank = Math.AbsFloat(Math.Atan2(owner.GetTransformAxis(0)[1], owner.GetTransformAxis(1)[1])) * Math.RAD2DEG;
		if (bank > m_fMaxBank)
			return "Level the wings first";
		return "";
	}

	//------------------------------------------------------------------------------------------------
	//! Server, from R3D_AutopilotPanelAction
	void Command(R3D_EAutopilotCommand command, float step)
	{
		if (!Replication.IsServer() || !m_Autopilot)
			return;
		if (command == R3D_EAutopilotCommand.ENGAGE)
		{
			Engage();
			return;
		}
		Follow();	// step on from what is being flown
		bool hold = m_Autopilot.GetMode() == R3D_EAutopilotMode.HOLD;
		// the target that is not turned stays exactly as it is
		float heading = m_Autopilot.GetHoldHeading();
		float altitude = m_Autopilot.GetTargetAltitude();
		switch (command)
		{
			case R3D_EAutopilotCommand.HEADING:
				m_iHeading = Wrap(m_iHeading + Math.Round(step));
				break;
			case R3D_EAutopilotCommand.ALTITUDE:
				m_iAltitude = Math.Clamp(m_iAltitude + Math.Round(step), 0, m_fMaxAltitude);
				break;
			case R3D_EAutopilotCommand.HOLD_HEADING:
				m_iHeading = HeadingNow();
				break;
			case R3D_EAutopilotCommand.HOLD_ALTITUDE:
				m_iAltitude = AltitudeNow();
				break;
		}
		if (command == R3D_EAutopilotCommand.HEADING || command == R3D_EAutopilotCommand.HOLD_HEADING)
		{
			m_bHeadingSet = !IsOn();	// only what is set while it is off waits for the next time
			heading = m_iHeading;
		}
		else
		{
			m_bAltitudeSet = !IsOn();
			altitude = m_iAltitude * FT;
		}
		// a route, landing or takeoff flown by script keeps its own way
		if (hold)
			m_Autopilot.EngageHold(heading, altitude);
		Replication.BumpMe();
	}

	//! Server: on or off
	protected void Engage()
	{
		if (IsOn())
		{
			m_Autopilot.Disengage();
			m_iSpeed = 0;
			m_bHeadingSet = false;
			m_bAltitudeSet = false;
			Replication.BumpMe();
			return;
		}
		if (!WhyNotEngage().IsEmpty())
			return;
		if (!m_bHeadingSet)
			m_iHeading = HeadingNow();
		if (!m_bAltitudeSet)
			m_iAltitude = AltitudeNow();
		m_bHeadingSet = false;
		m_bAltitudeSet = false;
		float kmh = m_Autopilot.GetFlownSpeed();
		m_iSpeed = Math.Round(kmh / 1.852);
		m_Autopilot.EngageHold(m_iHeading, m_iAltitude * FT, kmh);
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	override bool TextField(string f, out string text)
	{
		if (!f.StartsWith("AP"))
			return false;
		text = "";
		if (f == "AP")
		{
			text = "OFF";
			if (IsOn())
				text = "ON";
			return true;
		}
		if (f == "APHDG")
		{
			text = R3D_AircraftFlightData.Pad(m_iHeading, 3);
			return true;
		}
		if (f == "APALT")
		{
			text = m_iAltitude.ToString();
			return true;
		}
		if (f == "APSPD")
		{
			if (IsOn() && m_iSpeed > 0)
				text = m_iSpeed.ToString();
			return true;
		}
		return false;
	}
}

//! A control of the autopilot panel
class R3D_AutopilotPanelAction : ScriptedUserAction
{
	[Attribute("0", UIWidgets.ComboBox, "What it does", enums: ParamEnumArray.FromEnum(R3D_EAutopilotCommand))]
	protected R3D_EAutopilotCommand m_eCommand;

	[Attribute("0", UIWidgets.EditBox, "HEADING: degrees per use, ALTITUDE: feet per use; negative goes the other way")]
	protected float m_fStep;

	protected R3D_AutopilotPanelComponent m_Panel;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Panel = R3D_AutopilotPanelComponent.Cast(pOwnerEntity.FindComponent(R3D_AutopilotPanelComponent));
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (m_Panel && R3D_CrewAccess.TakeAction(pOwnerEntity))
			m_Panel.Command(m_eCommand, m_fStep);
	}

	override bool GetActionNameScript(out string outName)
	{
		if (!m_Panel || !GetUIInfo())
			return false;
		outName = WidgetManager.Translate(GetUIInfo().GetName());
		switch (m_eCommand)
		{
			case R3D_EAutopilotCommand.ENGAGE:
				if (m_Panel.IsOn())
					outName += " (on)";
				else
					outName += " (off)";
				break;
			case R3D_EAutopilotCommand.HEADING:
				outName += string.Format(" (%1)", R3D_AircraftFlightData.Pad(m_Panel.GetSelectedHeading(), 3));
				break;
			case R3D_EAutopilotCommand.ALTITUDE:
				outName += string.Format(" (%1 ft)", m_Panel.GetSelectedAltitude());
				break;
		}
		return true;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.PILOT);
		if (why.IsEmpty() && !m_Panel)
			why = "#R3D-UI_NotAvailable";
		if (why.IsEmpty() && m_eCommand == R3D_EAutopilotCommand.ENGAGE && !m_Panel.IsOn())
			why = m_Panel.WhyNotEngage();
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}
}
