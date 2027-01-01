//! Game Master command bar (Arma Reforger): it was made for groups and factions and is drawn again only when one of those is
//! selected, so the flight orders of an aircraft would never come up. Any change of the selection draws it again now.
modded class SCR_CommandToolbarEditorUIComponent
{
	protected SCR_BaseEditableEntityFilter m_R3D_Selected;

	override void OnInputDeviceIsGamepad(bool isGamepad)
	{
		if (!m_R3D_Selected)
			m_R3D_Selected = SCR_BaseEditableEntityFilter.GetInstance(EEditableEntityState.SELECTED, true);
		if (m_R3D_Selected)
		{
			m_R3D_Selected.GetOnChanged().Remove(OnFilterChange);
			if (!isGamepad)
				m_R3D_Selected.GetOnChanged().Insert(OnFilterChange);
		}
		super.OnInputDeviceIsGamepad(isGamepad);
	}

	override void HandlerDeattached(Widget w)
	{
		if (m_R3D_Selected)
			m_R3D_Selected.GetOnChanged().Remove(OnFilterChange);
		super.HandlerDeattached(w);
	}
}
