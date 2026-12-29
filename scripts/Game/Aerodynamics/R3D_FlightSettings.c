//! The player's own flight settings, saved with the game's settings. Settings menu, Gameplay page.
class R3D_FlightSettings : ModuleGameSettings
{
	[Attribute("1", UIWidgets.ComboBox, "Keyboard and mouse: the stick stops short of the stall", "", ParamEnumArray.FromEnum(R3D_EFlightSwitch))]
	int m_iStallGuard;

	protected static bool s_bRead;
	protected static bool s_bStallGuard = true;

	static bool IsStallGuardOn()
	{
		if (!s_bRead)
			Read();
		return s_bStallGuard;
	}

	//! Again from the saved settings (the menu changed them)
	static void Read()
	{
		s_bRead = true;
		BaseContainer settings = GetGame().GetGameUserSettings().GetModule("R3D_FlightSettings");
		int guard;
		if (settings && settings.Get("m_iStallGuard", guard))
			s_bStallGuard = guard != 0;
	}
}

enum R3D_EFlightSwitch
{
	OFF,
	ON
}

modded class SCR_GameplaySettingsSubMenu
{
	protected static const ResourceName R3D_ROW = "{4B5AE6E64037FFB4}UI/layouts/WidgetLibrary/ComboBox/WLib_ComboBox.layout";

	override void OnTabCreate(Widget menuRoot, ResourceName buttonsLayout, int index)
	{
		super.OnTabCreate(menuRoot, buttonsLayout, index);
		// a row under the game's own "mouse control in aircraft"
		Widget neighbour = GetRootWidget().FindAnyWidget("MouseControlAircraft");
		if (!neighbour || !m_wScroll)
			return;
		Widget row = GetGame().GetWorkspace().CreateWidgets(R3D_ROW, neighbour.GetParent());
		if (!row)
			return;
		row.SetName("R3D_StallGuard");
		SCR_ComboBoxComponent combo = SCR_ComboBoxComponent.Cast(row.FindHandler(SCR_ComboBoxComponent));
		if (!combo)
		{
			row.RemoveFromHierarchy();
			return;
		}
		combo.SetLabel("Airplanes: keys and mouse stop short of the stall");
		combo.ClearAll();
		combo.AddItem("Off");
		combo.AddItem("On", true);
		SCR_SettingBindingGameplay binding = new SCR_SettingBindingGameplay("R3D_FlightSettings", "m_iStallGuard", "R3D_StallGuard");
		m_aSettingsBindings.Insert(binding);
		binding.LoadEntry(m_wScroll);
		binding.GetEntryChangedInvoker().Insert(OnStallGuardChanged);
	}

	protected void OnStallGuardChanged(SCR_SettingsBindingBase binding)
	{
		OnMenuItemChanged(binding);
		R3D_FlightSettings.Read();
	}
}
