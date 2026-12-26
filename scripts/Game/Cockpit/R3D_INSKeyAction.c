enum R3D_EINSKey
{
	PAGE,		// page knob one step on (POS, INS, DEST, STR, MSN; stops at MSN)
	MODE,		// mode knob one step on (OFF, FAST, NORM, NAV; stops at NAV)
	DEST_NEXT,	// next destination
	DEST_PREV,	// previous destination
	MARK,		// store the present position as MARK
	PAGE_BACK,	// page knob one step back (stops at POS)
	MODE_BACK,	// mode knob one step back (stops at OFF)
	DIGIT,		// keypad digit m_iDigit into the scratchpad
	CLR,		// take back the last digit
	USE,		// the eight digits become the next waypoint, which is selected
	SELECT,		// side key next to MSN line m_iRow: that destination becomes the steerpoint
	STR_NEXT,	// STR knob: next steerpoint
	STR_PREV,	// STR knob: previous steerpoint
	FACK,		// clears the message on the status line
	DOT			// dot: splits a short grid, "61.280"
}

//! A key or knob of the navigation computer (R3D_INSComponent) in the cockpit (Arma Reforger mod R3D Core).
//! Knobs and destination keys step a vehicle signal on the server through the airplane controller (replicated);
//! MRK asks the computer to store the present position. Its name shows the knob's setting.
class R3D_INSKeyAction : ScriptedUserAction
{
	[Attribute("0", UIWidgets.ComboBox, "Which key or knob", enums: ParamEnumArray.FromEnum(R3D_EINSKey))]
	protected R3D_EINSKey m_eKey;

	[Attribute("3", UIWidgets.ComboBox, "Who may use it (PILOT: in a pilot seat)", enums: ParamEnumArray.FromEnum(R3D_ECrewRole))]
	protected R3D_ECrewRole m_eWho;

	[Attribute("0", UIWidgets.EditBox, "DIGIT: which digit, 0..9")]
	protected int m_iDigit;

	[Attribute("0", UIWidgets.EditBox, "SELECT: row of the MSN page, 0..2 (side keys L1..L3)")]
	protected int m_iRow;

	protected ADM_AirplaneControllerComponent m_Controller;
	protected R3D_INSComponent m_INS;

	static string PageName(int page)
	{
		array<string> names = {"POS", "INS", "DEST", "STR", "MSN"};
		if (!names.IsIndexValid(page))
			return "";
		return names[page];
	}

	static string ModeName(int mode)
	{
		array<string> names = {"OFF", "FAST", "NORM", "NAV"};
		if (!names.IsIndexValid(mode))
			return "";
		return names[mode];
	}

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		IEntity root = pOwnerEntity.GetRootParent();
		m_Controller = ADM_AirplaneControllerComponent.Cast(root.FindComponent(ADM_AirplaneControllerComponent));
		m_INS = R3D_INSComponent.Cast(root.FindComponent(R3D_INSComponent));
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!m_Controller || !m_INS || !m_Controller.TakeAction())
			return;
		switch (m_eKey)
		{
			case R3D_EINSKey.PAGE:
			{
				int page = Math.Min(m_INS.GetPage() + 1, R3D_INSComponent.PAGES - 1);
				m_Controller.Rpc_Server_SetSignalValue(R3D_INSComponent.SIG_PAGE, page);
				break;
			}
			case R3D_EINSKey.PAGE_BACK:
			{
				int pageB = Math.Max(m_INS.GetPage() - 1, 0);
				m_Controller.Rpc_Server_SetSignalValue(R3D_INSComponent.SIG_PAGE, pageB);
				break;
			}
			case R3D_EINSKey.MODE:
			{
				int mode = Math.Min(m_INS.GetMode() + 1, R3D_INSComponent.MODES - 1);
				m_Controller.Rpc_Server_SetSignalValue(R3D_INSComponent.SIG_MODE, mode);
				break;
			}
			case R3D_EINSKey.MODE_BACK:
			{
				int modeB = Math.Max(m_INS.GetMode() - 1, 0);
				m_Controller.Rpc_Server_SetSignalValue(R3D_INSComponent.SIG_MODE, modeB);
				break;
			}
			case R3D_EINSKey.DIGIT:
				m_INS.ServerDigit(m_iDigit);
				break;
			case R3D_EINSKey.CLR:
				m_INS.ServerClear();
				break;
			case R3D_EINSKey.USE:
			{
				m_INS.ServerUse(m_Controller);
				break;
			}
			case R3D_EINSKey.SELECT:
			{
				int sel = m_INS.MsnDest(m_iRow);
				if (sel >= 0)
				{
					m_Controller.Rpc_Server_SetSignalValue(R3D_INSComponent.SIG_DEST, sel);
					m_Controller.Rpc_Server_SetSignalValue(R3D_INSComponent.SIG_STEER, sel);
				}
				break;
			}
			case R3D_EINSKey.STR_NEXT:
			case R3D_EINSKey.STR_PREV:
			{
				int count = m_INS.GetDestCount();
				if (count == 0)
					return;
				int by = 1;
				if (m_eKey == R3D_EINSKey.STR_PREV)
					by = count - 1;
				int str = m_INS.GetSteer();
				if (str < 0)
					str = 0;
				str = (str + by) % count;
				m_Controller.Rpc_Server_SetSignalValue(R3D_INSComponent.SIG_STEER, str);
				break;
			}
			case R3D_EINSKey.FACK:
				m_INS.ServerFack();
				break;
			case R3D_EINSKey.DOT:
				m_INS.ServerDot();
				break;
			case R3D_EINSKey.DEST_NEXT:
			case R3D_EINSKey.DEST_PREV:
			{
				int n = m_INS.GetDestCount();
				if (n == 0)
					return;
				int step = 1;
				if (m_eKey == R3D_EINSKey.DEST_PREV)
					step = n - 1;
				int dest = m_INS.GetDest();
				if (dest < 0)
					dest = 0;
				dest = (dest + step) % n;
				m_Controller.Rpc_Server_SetSignalValue(R3D_INSComponent.SIG_DEST, dest);
				break;
			}
			case R3D_EINSKey.MARK:
				m_INS.ServerMark();
				break;
		}
	}

	override bool CanBePerformedScript(IEntity user)
	{
		if (!m_INS)
			return false;
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, m_eWho);
		if (!why.IsEmpty())
		{
			SetCannotPerformReason(why);
			return false;
		}
		string block = Block();
		if (!block.IsEmpty())
		{
			SetCannotPerformReason(block);
			return false;
		}
		return true;
	}

	//! Why this key does nothing now, "" when it does something
	protected string Block()
	{
		bool power = m_INS.GetMode() != R3D_EINSMode.OFF;
		switch (m_eKey)
		{
			case R3D_EINSKey.MARK:
				if (!m_INS.IsNav())
					return "INS not in NAV";
				break;
			case R3D_EINSKey.PAGE:
				if (m_INS.GetPage() >= R3D_INSComponent.PAGES - 1)
					return "Knob at its stop";
				break;
			case R3D_EINSKey.PAGE_BACK:
				if (m_INS.GetPage() <= 0)
					return "Knob at its stop";
				break;
			case R3D_EINSKey.MODE:
				if (m_INS.GetMode() >= R3D_INSComponent.MODES - 1)
					return "Knob at its stop";
				break;
			case R3D_EINSKey.MODE_BACK:
				if (m_INS.GetMode() <= 0)
					return "Knob at its stop";
				break;
			case R3D_EINSKey.DIGIT:
				if (!power)
					return "INS off";
				if (!m_INS.PadRoom())
					return "Grid full: USE or CLR";
				break;
			case R3D_EINSKey.CLR:
				if (m_INS.GetPad().IsEmpty())
					return "Nothing typed";
				break;
			case R3D_EINSKey.USE:
				if (!power)
					return "INS off";
				if (m_INS.GetPad().IsEmpty())
					return "Type a grid, or a destination number";
				break;
			case R3D_EINSKey.FACK:
				if (m_INS.GetMsg().IsEmpty())
					return "No message";
				break;
			case R3D_EINSKey.DOT:
				if (!power)
					return "INS off";
				if (!m_INS.DotFits())
					return "Dot after one to four digits";
				break;
			case R3D_EINSKey.STR_NEXT:
			case R3D_EINSKey.STR_PREV:
				if (m_INS.GetDestCount() == 0)
					return "No destinations";
				break;
			case R3D_EINSKey.SELECT:
				if (m_INS.GetPage() != R3D_EINSPage.MSN)
					return "Only on the MSN page";
				if (m_INS.MsnDest(m_iRow) < 0)
					return "No destination on this line";
				break;
		}
		return "";
	}

	override bool GetActionNameScript(out string outName)
	{
		if (!m_INS)
			return false;
		switch (m_eKey)
		{
			case R3D_EINSKey.PAGE: outName = "INS page: " + PageName(m_INS.GetPage()); return true;
			case R3D_EINSKey.MODE: outName = "INS mode: " + ModeName(m_INS.GetMode()); return true;
			case R3D_EINSKey.DEST_NEXT: outName = "INS next destination"; return true;
			case R3D_EINSKey.DEST_PREV: outName = "INS previous destination"; return true;
			case R3D_EINSKey.MARK: outName = "INS mark position"; return true;
			case R3D_EINSKey.PAGE_BACK: outName = "INS page: " + PageName(m_INS.GetPage()); return true;
			case R3D_EINSKey.MODE_BACK: outName = "INS mode: " + ModeName(m_INS.GetMode()); return true;
			case R3D_EINSKey.DIGIT: outName = "INS key " + m_iDigit.ToString(); return true;
			case R3D_EINSKey.CLR: outName = "INS clear last digit"; return true;
			case R3D_EINSKey.USE: outName = "INS use: grid to waypoint, number to steerpoint"; return true;
			case R3D_EINSKey.STR_NEXT: outName = "INS steerpoint: " + m_INS.DestName(m_INS.GetSteer()); return true;
			case R3D_EINSKey.STR_PREV: outName = "INS steerpoint: " + m_INS.DestName(m_INS.GetSteer()); return true;
			case R3D_EINSKey.FACK: outName = "INS acknowledge message"; return true;
			case R3D_EINSKey.DOT: outName = "INS dot (short grid)"; return true;
			case R3D_EINSKey.SELECT:
			{
				string dest = m_INS.DestName(m_INS.MsnDest(m_iRow));
				if (dest.IsEmpty())
					outName = "INS select destination";
				else
					outName = "INS steer to " + dest;
				return true;
			}
		}
		return false;
	}

	override bool HasLocalEffectOnlyScript()
	{
		return false;
	}
}
