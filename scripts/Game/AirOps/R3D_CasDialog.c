//! Native Reforger dialog. The radio wheel and the map wheel share one set of controls.
class R3D_CasDialog : SCR_ConfigurableDialogUi
{
	static const ResourceName EDIT = "{0022F0B45ADBC5AC}UI/layouts/WidgetLibrary/EditBox/WLib_EditBox.layout";
	static const ResourceName COMBO = "{4B5AE6E64037FFB4}UI/layouts/WidgetLibrary/ComboBox/WLib_ComboBox.layout";

	protected static R3D_CasDialog s_Open;
	protected SCR_PlayerController m_PC;
	protected Widget m_Form;
	protected SCR_EditBoxComponent m_Grid;
	protected SCR_ComboBoxComponent m_Target, m_Heading, m_Egress, m_Weapons, m_Passes, m_Flyover, m_Smoke;
	protected int m_iShownSmoke = -1;
	protected string m_sStatus;
	protected bool m_bWaiting;
	protected bool m_bGunLocked;
	protected int m_iState = -1;
	protected float m_fSinceReply;
	protected ref R3D_CasOrder m_Review;

	static R3D_CasDialog GetOpen() { return s_Open; }
	bool IsReady() { return !m_bWaiting && m_iState >= 0; }
	bool HasFlight() { return m_iState == R3D_ECasReply.ACTIVE || m_iState == R3D_ECasReply.CAN_RECALL; }
	bool NeedsClearance() { return m_iState == R3D_ECasReply.DANGER || m_iState == R3D_ECasReply.IDENTIFIED; }
	string GetStatus() { return m_sStatus; }

	static void Show()
	{
		if (s_Open || !SCR_PlayerController.GetLocalControlledEntity())
			return;
		R3D_CasDialog dlg = new R3D_CasDialog();
		SCR_ConfigurableDialogUi.CreateFromPreset(R3D_AirResupplyDialog.PRESETS, "R3D_Cas", dlg);
	}

	static void ShowAt(vector point)
	{
		Show();
		if (s_Open)
			s_Open.SetPoint(point);
	}

	protected SCR_ComboBoxComponent Choice(string label, array<string> items)
	{
		Widget field = GetGame().GetWorkspace().CreateWidgets(COMBO, m_Form);
		if (!field)
			return null;
		field.SetName(label);
		AlignableSlot.SetHorizontalAlign(field, LayoutHorizontalAlign.Stretch);
		AlignableSlot.SetPadding(field, 0, 3, 0, 3);
		SCR_ComboBoxComponent box = SCR_ComboBoxComponent.Cast(field.FindHandler(SCR_ComboBoxComponent));
		if (!box)
			return null;
		box.SetLabel(label);
		box.ClearAll();
		foreach (string item : items)
			box.AddItem(item);
		box.SetCurrentItem(0);
		return box;
	}

	override void OnMenuOpen(SCR_ConfigurableDialogUiPreset preset)
	{
		super.OnMenuOpen(preset);
		s_Open = this;
		m_PC = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		Widget content = GetRootWidget().FindAnyWidget("ContentLayoutContainer");
		m_Form = GetGame().GetWorkspace().CreateWidget(WidgetType.VerticalLayoutWidgetTypeID, WidgetFlags.VISIBLE, Color.FromInt(Color.WHITE), 0, content);
		AlignableSlot.SetHorizontalAlign(m_Form, LayoutHorizontalAlign.Stretch);
		Widget grid = GetGame().GetWorkspace().CreateWidgets(EDIT, m_Form);
		if (grid)
		{
			grid.SetName("CASGrid");
			AlignableSlot.SetHorizontalAlign(grid, LayoutHorizontalAlign.Stretch);
			m_Grid = SCR_EditBoxComponent.Cast(grid.FindHandler(SCR_EditBoxComponent));
		}
		if (m_Grid)
		{
			m_Grid.SetLabel("Grid • 6 digits");
			m_Grid.SetPlaceholderText("E / N   e.g. 013 022");
		}
		m_Target = Choice("Target", {"Area • any enemy", "Troops", "Vehicles / convoy", "Building"});
		array<string> directions = {"000°  North", "045°  North-east", "090°  East", "135°  South-east", "180°  South", "225°  South-west", "270°  West", "315°  North-west"};
		m_Heading = Choice("Attack heading", directions);
		m_Egress = Choice("Egress heading", directions);
		m_Flyover = Choice("First approach", {"Attack if identified", "Fly over to identify"});
		m_Weapons = Choice("Weapons", {"Gun + AGM-65 vs vehicles", "Gun only"});
		m_Passes = Choice("Passes", {"Until expended or recalled", "One pass", "Two passes", "Three passes"});
		m_Smoke = Choice("Friendly smoke", {"None", "Green", "Red", "Violet", "Yellow", "White"});
		if (m_Smoke)
			m_Smoke.SetVisible(false, false);
		if (!m_Grid || !m_Target || !m_Heading || !m_Egress || !m_Flyover || !m_Weapons || !m_Passes || !m_Smoke || !m_PC)
		{
			Receive(R3D_ECasReply.BLOCKED, "Radio controls unavailable");
			return;
		}
		R3D_CasOrder draft = m_PC.m_R3DCasDraft;
		if (draft && R3D_CasService.Now() < draft.m_fExpires)
		{
			SetPoint(draft.m_vPoint);
			m_Target.SetCurrentItem(draft.m_iTarget);
			m_Heading.SetCurrentItem(draft.m_iHeading / 45);
			m_Egress.SetCurrentItem(draft.m_iEgress / 45);
			m_Passes.SetCurrentItem(draft.m_iPasses);
			if (draft.m_bFlyover)
				m_Flyover.SetCurrentItem(1);
			if (draft.m_bGunsOnly)
				m_Weapons.SetCurrentItem(1);
		}
		m_PC.m_R3DCasDraft = null;
		Poll();
	}

	void SetFriendlySmoke(int color)
	{
		if (m_Smoke && NeedsClearance() && color >= 0 && color < m_Smoke.GetNumItems())
			m_Smoke.SetCurrentItem(color);
	}

	void SetPoint(vector p)
	{
		if (m_Grid)
			m_Grid.SetValue(R3D_CasGrid.Label(p));
	}

	protected void Poll()
	{
		m_bWaiting = true;
		m_fSinceReply = 0;
		if (m_iState < 0)
			SetMessage("Checking flight availability...");
		FindButton("confirm").SetEnabled(false);
		m_PC.R3D_CasSend(R3D_ECasRequest.STATUS);
	}

	protected R3D_CasOrder ReadOrder()
	{
		R3D_CasOrder order = new R3D_CasOrder();
		vector pos;
		if (!R3D_CasGrid.Parse(m_Grid.GetValue(), pos))
			return null;
		order.m_vPoint = pos;
		order.m_iTarget = m_Target.GetCurrentIndex();
		order.m_iHeading = 45 * m_Heading.GetCurrentIndex();
		order.m_iEgress = 45 * m_Egress.GetCurrentIndex();
		order.m_bFlyover = m_Flyover.GetCurrentIndex() == 1;
		if (NeedsClearance())
			order.m_iSmoke = m_Smoke.GetCurrentIndex();
		order.m_iPasses = m_Passes.GetCurrentIndex();
		order.m_bGunsOnly = m_Weapons.GetCurrentIndex() == 1 || (order.m_iTarget != 0 && order.m_iTarget != 2);
		return order;
	}

	void Receive(int state, string text)
	{
		m_bWaiting = false;
		m_fSinceReply = 0;
		m_iState = state;
		m_sStatus = text;
		if (state == R3D_ECasReply.ACCEPTED)
		{
			Close();
			return;
		}
		if (m_Smoke)
		{
			m_Smoke.SetVisible(NeedsClearance(), false);
			m_Smoke.SetEnabled(state != R3D_ECasReply.IDENTIFIED, false);
		}
		m_iShownSmoke = -1;
		if (!NeedsClearance())
		{
			m_Review = null;
			if (m_Smoke)
				m_Smoke.SetCurrentItem(0);
		}
		SetMessage(text);
		if (NeedsClearance())
			SetMessageColor(Color.FromInt(GUIColors.ORANGE_BRIGHT.PackToInt()));
		else
			SetMessageColor(Color.FromInt(Color.WHITE));
		SCR_InputButtonComponent confirm = FindButton("confirm");
		bool recall = state == R3D_ECasReply.CAN_RECALL;
		bool edit = !HasFlight() && state != R3D_ECasReply.BLOCKED;
		m_Form.SetVisible(edit);
		confirm.SetVisible(edit || recall, false);
		confirm.SetEnabled(edit || recall);
		if (NeedsClearance())
			FindButton("cancel").SetLabel("Close to throw smoke");
		else
			FindButton("cancel").SetLabel("Close");
		if (recall)
			confirm.SetLabel("Recall A-10");
		else if (NeedsClearance())
			confirm.SetLabel("Approve danger close");
		else
			confirm.SetLabel("Request support");
	}

	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);
		if (m_bIsClosing || !m_PC || !m_Grid || !m_Weapons || !m_Target)
			return;
		m_fSinceReply += tDelta;
		if (m_bWaiting)
		{
			if (m_fSinceReply > 8)
				Receive(R3D_ECasReply.BLOCKED, "No radio response. Retrying...");
			return;
		}
		if (NeedsClearance() && (m_fSinceReply >= 20 || !m_Review || !m_Review.Matches(ReadOrder())))
		{
			m_iState = -1;
			m_Review = null;
			Poll();
			return;
		}
		if ((HasFlight() || m_iState == R3D_ECasReply.BLOCKED) && m_fSinceReply >= 3)
		{
			Poll();
			return;
		}
		if (NeedsClearance() && m_iShownSmoke != m_Smoke.GetCurrentIndex())
		{
			m_iShownSmoke = m_Smoke.GetCurrentIndex();
			if (m_iShownSmoke > 0 && m_iState != R3D_ECasReply.IDENTIFIED)
				FindButton("confirm").SetLabel("Identify friendly smoke");
			else
				FindButton("confirm").SetLabel("Approve danger close");
		}
		int target = m_Target.GetCurrentIndex();
		bool missiles = target == 0 || target == 2;
		if (missiles == m_bGunLocked)
		{
			m_bGunLocked = !missiles;
			m_Weapons.SetEnabled(missiles, false);
			if (!missiles)
				m_Weapons.SetCurrentItem(1);
		}
	}

	override void OnConfirm()
	{
		if (HasFlight())
			CancelFlight();
		else
			Submit();
	}

	void Submit()
	{
		if (!IsReady() || HasFlight() || m_iState == R3D_ECasReply.BLOCKED)
			return;
		R3D_CasOrder order = ReadOrder();
		if (!order)
		{
			Receive(R3D_ECasReply.ERROR, "Enter six digits, e.g. 013 022, or pick a square on the map.");
			return;
		}
		int op = R3D_ECasRequest.ORDER;
		if (NeedsClearance() && m_Review && m_Review.Matches(order))
			op = R3D_ECasRequest.CLEAR;
		m_Review = order;
		m_bWaiting = true;
		m_fSinceReply = 0;
		FindButton("confirm").SetEnabled(false);
		m_PC.R3D_CasSend(op, order.m_vPoint, order);
	}

	void CancelFlight()
	{
		if (!IsReady() || m_iState != R3D_ECasReply.CAN_RECALL)
			return;
		m_bWaiting = true;
		m_fSinceReply = 0;
		FindButton("confirm").SetEnabled(false);
		m_PC.R3D_CasSend(R3D_ECasRequest.RECALL);
	}

	override void OnMenuClose()
	{
		// Save settings only. Reopening checks eligibility and requires a fresh request and clearance.
		if (NeedsClearance() && m_PC && m_Review)
		{
			m_Review.m_fExpires = R3D_CasService.Now() + 90;
			m_PC.m_R3DCasDraft = m_Review;
		}
		if (s_Open == this)
			s_Open = null;
		super.OnMenuClose();
	}
}
