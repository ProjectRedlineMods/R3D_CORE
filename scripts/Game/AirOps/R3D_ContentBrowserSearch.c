//! Game Master entity browser (Arma Reforger): the search box looks through translated names only, so a name written straight
//! into a prefab, as the aircraft have, was never found. Those are added to the result here.
modded class SCR_ContentBrowserEditorComponent
{
	override void FilterEntries()
	{
		string wanted = m_sCurrentSearchText.Trim();
		wanted.ToLower();
		if (wanted.IsEmpty() || GetExtendedEntity())
		{
			super.FilterEntries();
			return;
		}

		// what the labels alone let through, then the engine's own search
		string typed = m_sCurrentSearchText;
		m_sCurrentSearchText = string.Empty;
		super.FilterEntries();
		array<int> all = {};
		all.Copy(m_aFilteredPrefabIDs);
		m_sCurrentSearchText = typed;
		super.FilterEntries();

		int found = m_aFilteredPrefabIDs.Count();
		foreach (int id : all)
		{
			SCR_EditableEntityUIInfo info = GetInfo(id);
			if (!info || m_aFilteredPrefabIDs.Contains(id))
				continue;
			string name = info.GetName();
			if (name.StartsWith("#"))
				continue;
			name.ToLower();
			if (name.Contains(wanted))
				m_aFilteredPrefabIDs.Insert(id);
		}
		if (m_aFilteredPrefabIDs.Count() == found)
			return;
		m_iFilteredPrefabIDsCount = m_aFilteredPrefabIDs.Count();
		Event_OnBrowserEntriesFiltered.Invoke();
	}
}
