//! The game's own map in a widget of a cockpit screen (Arma Reforger). There is one map in the game and one part of it in view,
//! so it stops while the player has any other map open, and every cockpit screen shows the same part.
modded class SCR_MapEntity
{
	protected static const ResourceName R3D_CONFIG = "{A786DD4868598F15}Configs/Map/MapPlain.conf";

	protected static const float R3D_NAME_SCALE = 0.8;
	protected static const float R3D_LEAST_GRID = 500;	// metres between grid lines close in
	protected static const float R3D_GRID_ALPHA = 0.35;

	protected ref MapConfiguration m_R3DConfig;
	protected bool m_bR3DCockpit;
	protected IEntity m_R3DUser;	// aircraft it is shown in
	protected bool m_bR3DUsed;		// a cockpit map was up since the player's map was last open

	//! False while another map is open
	bool R3D_OpenCockpit(IEntity aircraft)
	{
		if (m_bIsOpen)
			return false;
		m_R3DUser = aircraft;
		if (m_bR3DCockpit)
			return true;
		if (!m_R3DConfig)
		{
			Resource file = BaseContainerTools.LoadContainer(R3D_CONFIG);
			if (!file || !file.IsValid())
				return false;
			SCR_MapConfig source = SCR_MapConfig.Cast(BaseContainerTools.CreateInstanceFromContainer(file.GetResource().ToBaseContainer()));
			if (!source)
				return false;
			MapConfiguration config = new MapConfiguration();
			SetupLayersAndProps(config, source);
			R3D_ScaleNames(config);
			R3D_ThinGrid(config);
			m_R3DConfig = config;
		}
		R3D_SetIcons(m_R3DConfig);
		InitLayers(m_R3DConfig);
		EnableGrid(true);
		EnableVisualisation(true);
		m_bR3DCockpit = true;
		m_bR3DUsed = true;
		return true;
	}

	//! Names in a size for a small screen. The configuration is this map's own copy.
	protected void R3D_ScaleNames(MapConfiguration config)
	{
		if (!config.DescriptorDefsConfig || !config.DescriptorDefsConfig.m_aDescriptorDefaults)
			return;
		foreach (SCR_DescriptorDefaultsBase defaults : config.DescriptorDefsConfig.m_aDescriptorDefaults)
		{
			SCR_DescriptorDefText name = SCR_DescriptorDefText.Cast(defaults);
			if (name)
				name.m_fTextSize = name.m_fTextSize * R3D_NAME_SCALE;
			SCR_DescriptorDefIconText icon = SCR_DescriptorDefIconText.Cast(defaults);
			if (icon)
				icon.m_fTextSize = icon.m_fTextSize * R3D_NAME_SCALE;
		}
	}

	//! Fewer and fainter grid lines, also this map's own copy
	protected void R3D_ThinGrid(MapConfiguration config)
	{
		foreach (SCR_LayerConfiguration layer : config.LayerConfig.m_aLayers)
			layer.m_fGridSquareSize = Math.Max(layer.m_fGridSquareSize, R3D_LEAST_GRID);
		foreach (SCR_MapPropsConfig props : config.MapPropsConfig.m_aMapPropConfigs)
		{
			SCR_GridPropsConfig grid = SCR_GridPropsConfig.Cast(props);
			if (grid)
				grid.m_LineColor = new Color(0, 0, 0, R3D_GRID_ALPHA);
		}
	}

	//! Icons and their sizes are the same for every map in the game, and the game sets them only when it loads a configuration
	protected void R3D_SetIcons(MapConfiguration config)
	{
		SCR_MapDescriptorDefaults icons = config.DescriptorDefsConfig;
		if (!icons)
			return;
		SCR_DescriptorDefaultsBase.SetGlobals(icons.m_iImagesetIconSize, icons.m_fReferencePixPerUnit);
		SetupDescriptorTypes(icons);
	}

	//! aircraft: only when it is the one that shows the map, null for any
	void R3D_CloseCockpit(IEntity aircraft = null)
	{
		if (!m_bR3DCockpit || (aircraft && aircraft != m_R3DUser))
			return;
		m_bR3DCockpit = false;
		EnableVisualisation(false);
	}

	//! middle: world, across: metres from the left edge to the right
	void R3D_ShowCockpit(notnull CanvasWidget view, vector middle, float across)
	{
		float width, height;
		view.GetScreenSize(width, height);
		float unit = view.PixelPerUnit();
		if (width < 1 || height < 1 || unit <= 0 || across <= 0)
			return;	// not laid out yet
		float zoom = width / across;	// pixels a metre
		for (int i = 0; i < LayerCount(); i++)
		{
			if (zoom < GetLayer(i).GetCeiling())
				continue;
			if (i != GetLayerIndex())
				SetLayer(i);
			break;
		}
		ZoomChange(zoom / unit);
		float x = (middle[0] - m_iMapOffsetX) * zoom;
		float y = (m_iMapSizeY - middle[2] + m_iMapOffsetY) * zoom;	// the map counts down from the north
		PosChange(width * 0.5 - x, height * 0.5 - y);
		vector half = Vector(across * 0.5, 0, across * 0.5 * height / width);
		SetFrame(middle - half, middle + half);
	}

	//! The same view moved and, where it has to be, narrowed, so that it shows nothing outside the terrain.
	//! across: metres from the left edge to the right, never more than most (0 to 1) of the terrain's shorter side.
	//! shape: height of the view by its width, up to 1
	vector R3D_KeepOnTerrain(vector middle, inout float across, float shape, float most)
	{
		vector kept = middle;
		if (m_iMapSizeX <= 0 || m_iMapSizeY <= 0)
			return kept;
		across = Math.Min(across, Math.Min(m_iMapSizeX, m_iMapSizeY) * most);
		float half = across * 0.5;
		kept[0] = Math.Clamp(middle[0], m_iMapOffsetX + half, m_iMapOffsetX + m_iMapSizeX - half);
		half *= shape;
		kept[2] = Math.Clamp(middle[2], m_iMapOffsetY + half, m_iMapOffsetY + m_iMapSizeY - half);
		return kept;
	}

	vector R3D_GetMapSize()
	{
		return Vector(m_iMapSizeX, m_iMapSizeY, 0);
	}

	override void OpenMap(MapConfiguration config)
	{
		if (config)
			R3D_CloseCockpit();
		if (config && m_bR3DUsed)
			R3D_SetIcons(config);
		super.OpenMap(config);
	}

	//! The engine keeps one zoom and place for every map: give it those of the player's map before anything else moves it
	override protected void OnMapOpen(MapConfiguration config)
	{
		if (m_bR3DUsed)
		{
			m_bR3DUsed = false;
			m_MapWidget.SetSizeInUnits(R3D_GetMapSize());
			float unit = m_MapWidget.PixelPerUnit();
			if (unit > 0)
				ZoomChange(m_fZoomPPU / unit);
			PosChange(m_Workspace.DPIScale(m_iPanX), m_Workspace.DPIScale(m_iPanY));
		}
		super.OnMapOpen(config);
	}
}

[ComponentEditorProps(category: "R3D/Cockpit", description: "Shows the game's map around the aircraft on a page of its cockpit screens")]
class R3D_MapScreenComponentClass : R3D_ScopeScreenComponentClass
{
}

//! Moving map on R3D_MFDComponent screens: the game's own map, north up, the aircraft in the middle. The range chosen for the
//! page (R3D_MFDPage, Ranges) is from the aircraft to the side of the map; give the map pages of all screens the same
//! Range Key, as they can only show the same part. While the player has the normal map open the page shows no map.
//! In the screen's layout: a FrameWidget (m_sHolder) the map goes into and over it a square CanvasWidget (m_sCanvas) with the
//! same middle, both shown only by the map page.
class R3D_MapScreenComponent : R3D_ScopeScreenComponent
{
	[Attribute("MapHolder", UIWidgets.EditBox, "Name of the FrameWidget the map goes into")]
	protected string m_sHolder;

	[Attribute("MapWash", UIWidgets.EditBox, "Name of a plain ImageWidget over the map that takes strength out of its colours. Leave out of the layout for none")]
	protected string m_sWash;

	[Attribute("0.25", UIWidgets.Slider, "How much of the map that image covers", "0 1 0.05")]
	protected float m_fWash;

	protected static const ResourceName LAYOUT = "{0651202E9F2646DE}UI/layouts/Map/Map.layout";

	protected static const int BLACK = 0xFF000000;

	protected ref map<string, CanvasWidget> m_mMaps = new map<string, CanvasWidget>();	// by slot; null when it did not load
	protected bool m_bOpen;

	//------------------------------------------------------------------------------------------------
	override protected void DrawPicture(IEntity owner, string slot, string page)
	{
		float range = m_MFD.GetRange(slot, m_MFD.GetShownPage(slot));
		if (range <= 0)
			range = 5 * R3D_MFDPage.NAUTICAL_MILE;
		m_fMidX = m_fSize * 0.5;
		m_fMidY = m_fSize * 0.5;
		m_fReach = m_fSize * 0.5;
		if (!IsInside(owner))
		{
			CoverMap(slot, 0);
			CanvasWidget unused = m_mMaps.Get(slot);
			if (unused)
				unused.SetVisible(false);
			OnNothingShown();
			return;
		}
		CanvasWidget view = GetMap(slot);
		SCR_MapEntity atlas = SCR_MapEntity.GetMapInstance();
		bool open = view && atlas && atlas.R3D_OpenCockpit(owner);
		if (view)
			view.SetVisible(open);
		if (!open)
		{
			CoverMap(slot, 0);
			Text("NO MAP", m_fSize * 0.42, m_fSize * 0.5, WHITE);
			return;
		}
		m_bOpen = true;
		CoverMap(slot, m_fWash);
		atlas.R3D_ShowCockpit(view, owner.GetOrigin(), range * 2);
		int color = m_ScaleColor.PackToInt();
		Line(Corners(m_fMidX, m_fMidY, m_fReach * 0.5, 48, 0), 5, BLACK, true);
		Line(Corners(m_fMidX, m_fMidY, m_fReach * 0.5, 48, 0), 2, color, true);
		Text(RangeText(range * 0.5), m_fMidX + m_fReach * 0.37, m_fMidY - m_fReach * 0.42, BLACK);
		vector nose = owner.VectorToParent(vector.Forward);
		float turn = Math.Atan2(nose[0], nose[2]) * Math.RAD2DEG;
		Aircraft(m_fMidX, m_fMidY, turn, BLACK, 0.047, 12);
		Aircraft(m_fMidX, m_fMidY, turn, WHITE, 0.04, 6);
	}

	//! The map is only for a player in a seat or standing inside: two aircraft side by side can't show different places
	protected bool IsInside(IEntity owner)
	{
		IEntity player = SCR_PlayerController.GetLocalControlledEntity();
		if (!player)
			return false;
		if (player.GetRootParent() == owner.GetRootParent())
			return true;
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(owner);
		return controller && controller.IsInCabin(player);	// on their feet
	}

	protected void CoverMap(string slot, float part)
	{
		Widget wash = m_MFD.GetScreenWidget(slot, m_sWash);
		if (wash)
			wash.SetOpacity(part);
	}

	//! 0: the map as it is, 1: only the plain image
	void SetWash(float part)
	{
		m_fWash = part;
	}

	//! The map widget of this screen, made the first time its page is up
	protected CanvasWidget GetMap(string slot)
	{
		if (m_mMaps.Contains(slot))
			return m_mMaps.Get(slot);
		Widget holder = m_MFD.GetScreenWidget(slot, m_sHolder);
		if (!holder)
			return null;
		CanvasWidget view;
		SCR_MapEntity atlas = SCR_MapEntity.GetMapInstance();
		if (!atlas)
			return null;
		Widget root = GetGame().GetWorkspace().CreateWidgets(LAYOUT, holder);
		if (root)
		{
			FrameSlot.SetAnchorMin(root, 0, 0);
			FrameSlot.SetAnchorMax(root, 1, 1);
			FrameSlot.SetOffsets(root, 0, 0, 0, 0);
			// the layout also has the tools of the player's map: only the map itself stays
			view = CanvasWidget.Cast(root.FindAnyWidget(SCR_MapConstants.MAP_WIDGET_NAME));
			Widget keep = view;
			while (keep && keep != root)
			{
				Widget parent = keep.GetParent();
				Widget part = parent.GetChildren();
				while (part)
				{
					Widget next = part.GetSibling();
					if (part != keep)
						part.RemoveFromHierarchy();
					part = next;
				}
				keep = parent;
			}
		}
		if (view)
			view.SetSizeInUnits(atlas.R3D_GetMapSize());
		else
			Print("R3D_MapScreenComponent: no map widget from " + LAYOUT, LogLevel.WARNING);
		m_mMaps.Set(slot, view);
		return view;
	}

	override protected void OnNothingShown()
	{
		if (!m_bOpen)
			return;
		m_bOpen = false;
		SCR_MapEntity atlas = SCR_MapEntity.GetMapInstance();
		if (atlas)
			atlas.R3D_CloseCockpit(GetOwner());
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame())
			OnNothingShown();
		super.OnDelete(owner);
	}
}
