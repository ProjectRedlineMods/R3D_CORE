enum R3D_EINSKey
{
	PAGE,		// page knob one step on (POS, INS, DEST, STR, MSN, round again)
	MODE,		// mode knob one step on (OFF, FAST, NORM, NAV, back to OFF)
	DEST_NEXT,	// next destination
	DEST_PREV,	// previous destination
	MARK		// store the present position as MARK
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
				int page = m_INS.GetPage() + 1;
				if (page >= R3D_INSComponent.PAGES)
					page = 0;
				m_Controller.Rpc_Server_SetSignalValue(R3D_INSComponent.SIG_PAGE, page);
				break;
			}
			case R3D_EINSKey.MODE:
			{
				int mode = m_INS.GetMode() + 1;
				if (mode >= R3D_INSComponent.MODES)
					mode = 0;
				m_Controller.Rpc_Server_SetSignalValue(R3D_INSComponent.SIG_MODE, mode);
				break;
			}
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
		if (m_eKey == R3D_EINSKey.MARK && !m_INS.IsNav())
		{
			SetCannotPerformReason("INS not in NAV");
			return false;
		}
		return true;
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
		}
		return false;
	}

	override bool HasLocalEffectOnlyScript()
	{
		return false;
	}
}
