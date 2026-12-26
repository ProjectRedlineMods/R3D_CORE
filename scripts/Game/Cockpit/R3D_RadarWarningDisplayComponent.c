//! Draws onto the face of a radar warning display, from the warnings the crew's machine has (R3D_RadarWarningSign).
//! Places are in face units: 0..1 to the right and 0..1 down from the top left corner of the face.
[BaseContainerProps()]
class R3D_RadarWarningFace
{
	protected static const float UNITS = 512;	// of the layout's canvas

	[Attribute("1", UIWidgets.EditBox, "Width of the face divided by its height", params: "0.01 100")]
	float m_fAspect;

	protected ref array<ref CanvasWidgetCommand> m_aCommands;
	protected float m_fSize;	// of the canvas in pixels, in which it draws: follows the player's screen and interface scale

	//! signs: the most urgent first. time: seconds, for blinking
	void Draw(notnull array<ref CanvasWidgetCommand> commands, notnull array<ref R3D_RadarWarningSign> signs, float time)
	{
		m_aCommands = commands;
		m_fSize = GetGame().GetWorkspace().DPIScale(UNITS);
	}

	//! On and off, times a second
	protected static bool Blink(float time, float rate)
	{
		return Math.Repeat(time * rate, 1) < 0.5;
	}

	//! x, y, r: pixels of the canvas; r is measured down the face, so that a circle is round on it
	protected array<float> Ring(float x, float y, float r, int corners, float firstCorner = 0)
	{
		array<float> v = {};
		for (int i = 0; i < corners; i++)
		{
			float a = (firstCorner + 360.0 * i / corners) * Math.DEG2RAD;
			v.Insert(x + Math.Sin(a) * r / m_fAspect);
			v.Insert(y - Math.Cos(a) * r);
		}
		return v;
	}

	protected void Line(array<float> vertices, float width, int color, bool closed)
	{
		LineDrawCommand line = new LineDrawCommand();
		line.m_iColor = color;
		line.m_fWidth = width;
		line.m_Vertices = vertices;
		line.m_bShouldEnclose = closed;
		m_aCommands.Insert(line);
	}

	protected void Fill(array<float> vertices, int color)
	{
		PolygonDrawCommand fill = new PolygonDrawCommand();
		fill.m_iColor = color;
		fill.m_Vertices = vertices;
		m_aCommands.Insert(fill);
	}
}

//! A round scope: the aircraft in the middle, its nose up, a symbol in the direction of each source, nearer the middle the
//! stronger it is. S: a search radar, T: one that tracks, T in a flashing box: locked on, M in a flashing circle: a guided
//! projectile. The circles and ticks are the cockpit's own.
[BaseContainerProps()]
class R3D_RadarScopeFace : R3D_RadarWarningFace
{
	[Attribute("0.45", UIWidgets.EditBox, "Radius of the scale, for the weakest source, face units", params: "0 0.5")]
	protected float m_fOuter;

	[Attribute("0.12", UIWidgets.EditBox, "Radius for the strongest source, face units", params: "0 0.5")]
	protected float m_fInner;

	[Attribute("0.05", UIWidgets.EditBox, "Half the height of a symbol, face units", params: "0 0.5")]
	protected float m_fSymbol;

	[Attribute("0.2 1 0.3 1", UIWidgets.ColorPicker, "Colour of the symbols")]
	protected ref Color m_Color;

	override void Draw(notnull array<ref CanvasWidgetCommand> commands, notnull array<ref R3D_RadarWarningSign> signs, float time)
	{
		super.Draw(commands, signs, time);
		int color = m_Color.PackToInt();
		foreach (R3D_RadarWarningSign sign : signs)
		{
			float a = sign.m_fSide * Math.DEG2RAD;
			float r = Math.Lerp(m_fOuter - m_fSymbol, m_fInner, sign.m_fStrength) * m_fSize;
			float x = m_fSize * 0.5 + Math.Sin(a) * r / m_fAspect;
			float y = m_fSize * 0.5 - Math.Cos(a) * r;
			float s = m_fSymbol * m_fSize;
			switch (sign.m_eLevel)
			{
				case R3D_ERadarWarning.SEARCH:
					LetterS(x, y, s, color);
					break;
				case R3D_ERadarWarning.TRACK:
					LetterT(x, y, s, color);
					break;
				case R3D_ERadarWarning.LOCK:
					LetterT(x, y, s, color);
					if (Blink(time, 3))
						Line(Ring(x, y, s * 2.1, 4, 45), s * 0.25, color, true);
					break;
				case R3D_ERadarWarning.INCOMING:
					LetterM(x, y, s, color);
					if (Blink(time, 5))
						Line(Ring(x, y, s * 1.7, 20), s * 0.25, color, true);
					break;
			}
		}
	}

	//! The circles, the ticks every 30 degrees and the aircraft in the middle, for a face that has no instrument behind it
	void DrawScale(notnull array<ref CanvasWidgetCommand> commands)
	{
		m_aCommands = commands;
		m_fSize = GetGame().GetWorkspace().DPIScale(UNITS);
		float mid = m_fSize * 0.5;
		int color = Color.FromRGBA(70, 150, 95, 255).PackToInt();
		Line(Ring(mid, mid, m_fOuter * m_fSize, 48), 2, color, true);
		Line(Ring(mid, mid, m_fOuter * m_fSize * 0.5, 36), 2, color, true);
		for (int i = 0; i < 12; i++)
		{
			float a = i * 30 * Math.DEG2RAD;
			float x = Math.Sin(a) * m_fSize / m_fAspect;
			float y = -Math.Cos(a) * m_fSize;
			array<float> tick = {mid + x * m_fOuter, mid + y * m_fOuter, mid + x * m_fOuter * 1.06, mid + y * m_fOuter * 1.06};
			Line(tick, 3, color, false);
		}
		Stroke(mid, mid, m_fSize * 0.03, {0, -1, 0, 1}, color);
		Stroke(mid, mid, m_fSize * 0.03, {-1, -0.1, 1, -0.1}, color);
		Stroke(mid, mid, m_fSize * 0.03, {-0.4, 0.9, 0.4, 0.9}, color);
	}

	//! Strokes, not text: a letter drawn as text is not centred on its place
	protected void Stroke(float x, float y, float s, array<float> points, int color)
	{
		array<float> v = {};
		for (int i = 0; i < points.Count(); i += 2)
		{
			v.Insert(x + points[i] * s / m_fAspect);
			v.Insert(y + points[i + 1] * s);
		}
		Line(v, s * 0.3, color, false);
	}

	protected void LetterS(float x, float y, float s, int color)
	{
		Stroke(x, y, s, {0.6, -0.8, 0.3, -1, -0.3, -1, -0.6, -0.7, -0.6, -0.3, -0.3, 0, 0.3, 0, 0.6, 0.3, 0.6, 0.7, 0.3, 1, -0.3, 1, -0.6, 0.8}, color);
	}

	protected void LetterT(float x, float y, float s, int color)
	{
		Stroke(x, y, s, {-0.7, -1, 0.7, -1}, color);
		Stroke(x, y, s, {0, -1, 0, 1}, color);
	}

	protected void LetterM(float x, float y, float s, int color)
	{
		Stroke(x, y, s, {-0.7, 1, -0.7, -1, 0, 0.2, 0.7, -1, 0.7, 1}, color);
	}
}

enum R3D_ERadarLampRule
{
	SIDE,		//!< the most urgent source lies in the lamp's direction: from m_fFrom to m_fTo degrees right of the nose
	SIDE_OTHER,	//!< another source does
	STRENGTH,	//!< the most urgent source is at least this strong (m_fFrom, 0..1)
	LEVEL,		//!< the most urgent source has at least this level (m_fFrom, R3D_ERadarWarning)
	LOCKED		//!< locked on, or a guided projectile on its way: flashes
}

//! One lamp of a panel
[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sName")]
class R3D_RadarLamp
{
	[Attribute("", UIWidgets.EditBox, "Name, for the reader only")]
	string m_sName;

	[Attribute("0 0 0", UIWidgets.EditBox, "Middle of the lamp: right, down, 0. Face units")]
	vector m_vPlace;

	[Attribute("0.02 0.02 0", UIWidgets.EditBox, "Half its width and height, face units")]
	vector m_vSize;

	[Attribute("0", UIWidgets.EditBox, "Turned to the right, degrees")]
	float m_fTurn;

	[Attribute("1", UIWidgets.CheckBox, "Round; otherwise a rectangle")]
	bool m_bRound;

	[Attribute("1 0.2 0.1 1", UIWidgets.ColorPicker, "Colour")]
	ref Color m_Color;

	[Attribute("0", UIWidgets.ComboBox, "Lit when", enums: ParamEnumArray.FromEnum(R3D_ERadarLampRule))]
	R3D_ERadarLampRule m_eRule;

	[Attribute("0", UIWidgets.EditBox, "Value of the rule, or start of the direction. A range may pass the tail: 170 to -170")]
	float m_fFrom;

	[Attribute("0", UIWidgets.EditBox, "End of the direction, degrees")]
	float m_fTo;
}

//! A panel of lamps around the outline of an aircraft
[BaseContainerProps()]
class R3D_RadarLampFace : R3D_RadarWarningFace
{
	[Attribute("", UIWidgets.Object, "Lamps")]
	protected ref array<ref R3D_RadarLamp> m_aLamps;

	override void Draw(notnull array<ref CanvasWidgetCommand> commands, notnull array<ref R3D_RadarWarningSign> signs, float time)
	{
		super.Draw(commands, signs, time);
		if (signs.IsEmpty() || !m_aLamps)
			return;
		foreach (R3D_RadarLamp lamp : m_aLamps)
		{
			if (IsLit(lamp, signs, time))
				Fill(Outline(lamp), lamp.m_Color.PackToInt());
		}
	}

	protected array<float> Outline(R3D_RadarLamp lamp)
	{
		int corners = 4;
		float reach = 1.41421;
		float first = 45;
		if (lamp.m_bRound)
		{
			corners = 16;
			reach = 1;
			first = 0;
		}
		float s = Math.Sin(lamp.m_fTurn * Math.DEG2RAD);
		float c = Math.Cos(lamp.m_fTurn * Math.DEG2RAD);
		array<float> v = {};
		for (int i = 0; i < corners; i++)
		{
			float a = (first + 360.0 * i / corners) * Math.DEG2RAD;
			// across in units of height, so that a turned lamp keeps its shape on the face
			float x = Math.Sin(a) * reach * lamp.m_vSize[0] * m_fAspect;
			float y = -Math.Cos(a) * reach * lamp.m_vSize[1];
			v.Insert((lamp.m_vPlace[0] + (x * c - y * s) / m_fAspect) * m_fSize);
			v.Insert((lamp.m_vPlace[1] + x * s + y * c) * m_fSize);
		}
		return v;
	}

	protected bool IsLit(R3D_RadarLamp lamp, array<ref R3D_RadarWarningSign> signs, float time)
	{
		R3D_RadarWarningSign worst = signs[0];
		switch (lamp.m_eRule)
		{
			case R3D_ERadarLampRule.SIDE:
				return IsBetween(worst.m_fSide, lamp.m_fFrom, lamp.m_fTo);
			case R3D_ERadarLampRule.SIDE_OTHER:
				for (int i = 1; i < signs.Count(); i++)
				{
					if (IsBetween(signs[i].m_fSide, lamp.m_fFrom, lamp.m_fTo))
						return true;
				}
				return false;
			case R3D_ERadarLampRule.STRENGTH:
				return worst.m_fStrength >= lamp.m_fFrom;
			case R3D_ERadarLampRule.LEVEL:
				return worst.m_eLevel >= lamp.m_fFrom;
			case R3D_ERadarLampRule.LOCKED:
				return worst.m_eLevel >= R3D_ERadarWarning.LOCK && Blink(time, 4);
		}
		return false;
	}

	//! Angles in degrees; the range runs to the right from `from` to `to`
	static bool IsBetween(float angle, float from, float to)
	{
		return to - from >= 360 || Math.Repeat(angle - from, 360) < Math.Repeat(to - from, 360);	// "to" belongs to the next lamp
	}
}

[ComponentEditorProps(category: "R3D/Radar", description: "Cockpit display of the radar warning receiver")]
class R3D_RadarWarningDisplayComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Shows the warnings of the aircraft's R3D_RadarWarningReceiverComponent on an instrument of the cockpit. The aircraft mod
//! gives a thin face (m_sMesh) that lies just over the instrument, in the aircraft's model space, and says how it is drawn
//! (m_Face). The face is transparent: what is dark in the picture shows the instrument itself.
//! Visual only and local: made at the first warning the local pilot gets, gone when they leave the pilot's seat, and
//! redrawn only while there is a warning.
class R3D_RadarWarningDisplayComponent : R3D_AircraftFrameComponent
{
	[Attribute("", UIWidgets.ResourceNamePicker, "Face over the instrument; its material must use \"$rendertarget\"", "xob")]
	protected ResourceName m_sMesh;

	[Attribute("{6A7D20F4C1E5C001}UI/layouts/Radar/R3D_RadarWarningDisplay.layout", UIWidgets.ResourceNamePicker, "Layout with an RTTextureWidget RTTexture0 and in it a CanvasWidget Canvas", "layout")]
	protected ResourceName m_sLayout;

	[Attribute("", UIWidgets.Object, "How the warnings are drawn")]
	protected ref R3D_RadarWarningFace m_Face;

	[Attribute("", UIWidgets.EditBox, "Instead of m_sMesh: slots of R3D_MFDComponent screens, space separated, whose layout has a CanvasWidget (m_sScreenCanvas) to draw on. Put it in a group that only a page of its own shows (R3D_MFDPage.m_sShow)")]
	protected string m_sScreens;

	[Attribute("WarningScope", UIWidgets.EditBox, "Name of that CanvasWidget")]
	protected string m_sScreenCanvas;

	protected ref array<string> m_aScreens = {};
	protected ref array<CanvasWidget> m_aCanvases = {};

	protected static const float STEP = 0.05;	// seconds between pictures

	protected R3D_RadarWarningReceiverComponent m_Receiver;
	protected IEntity m_Screen;
	protected Widget m_wRoot;
	protected RTTextureWidget m_wRT;
	protected CanvasWidget m_wCanvas;
	protected ref array<ref CanvasWidgetCommand> m_aCommands = {};
	protected float m_fTime;
	protected float m_fNext;
	protected bool m_bFailed;

	//! Drawing commands of the last picture, -1 while there is no display (for tests)
	int GetCommandCount()
	{
		if (!m_wCanvas && m_aCanvases.IsEmpty())
			return -1;
		return m_aCommands.Count();
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_fTime += timeSlice;
		if (m_fTime < m_fNext)
			return;
		m_fNext = m_fTime + STEP;
		array<ref R3D_RadarWarningSign> signs = m_Receiver.GetSigns();	// empty for anyone but the pilot
		if (!m_aScreens.IsEmpty())
		{
			DrawOnScreens(owner, signs);
			return;
		}
		if (signs.IsEmpty() && !m_wRoot)
			return;
		if (!R3D_RadarWarningReceiverComponent.IsLocalPlayerFlying(owner))
		{
			Close();
			return;
		}
		if (signs.IsEmpty())
		{
			if (m_aCommands.IsEmpty())
				return;
		}
		else if (!m_wCanvas && !Open(owner))
		{
			return;
		}
		m_aCommands.Clear();
		m_Face.Draw(m_aCommands, signs, m_fTime);
		m_wCanvas.SetDrawCommands(m_aCommands);
	}

	protected void DrawOnScreens(IEntity owner, array<ref R3D_RadarWarningSign> signs)
	{
		bool scale;
		if (m_aCanvases.Count() < m_aScreens.Count())
		{
			m_aCanvases.Clear();
			R3D_MFDComponent mfd = R3D_MFDComponent.Cast(owner.FindComponent(R3D_MFDComponent));
			if (!mfd)
				return;
			foreach (string slot : m_aScreens)
			{
				CanvasWidget canvas = CanvasWidget.Cast(mfd.GetScreenWidget(slot, m_sScreenCanvas));
				if (canvas)
					m_aCanvases.Insert(canvas);
			}
			if (m_aCanvases.Count() < m_aScreens.Count())
			{
				m_aCanvases.Clear();
				m_fNext = m_fTime + 1;	// the screens are not set up yet
				return;
			}
			scale = true;
		}
		// only the screens that show this page; one that comes back is drawn anew
		array<CanvasWidget> seen = {};
		GetSeen(owner, seen);
		foreach (CanvasWidget now : seen)
		{
			if (!m_aSeen.Contains(now))
				scale = true;
		}
		m_aSeen.Copy(seen);
		if (seen.IsEmpty())
			return;
		if (signs.IsEmpty() && !scale && !m_bDrawn)
			return;
		m_bDrawn = !signs.IsEmpty();
		m_aCommands.Clear();
		R3D_RadarScopeFace scope = R3D_RadarScopeFace.Cast(m_Face);
		if (scope)
			scope.DrawScale(m_aCommands);
		if (m_bDrawn)
			m_Face.Draw(m_aCommands, signs, m_fTime);
		foreach (CanvasWidget c : seen)
			c.SetDrawCommands(m_aCommands);
	}
	protected bool m_bDrawn;
	protected ref array<CanvasWidget> m_aSeen = {};

	protected void GetSeen(IEntity owner, notnull array<CanvasWidget> seen)
	{
		R3D_MFDComponent mfd = R3D_MFDComponent.Cast(owner.FindComponent(R3D_MFDComponent));
		if (!mfd || !mfd.IsDrawing())
			return;
		foreach (CanvasWidget canvas : m_aCanvases)
		{
			if (canvas && canvas.IsVisibleInHierarchy())
				seen.Insert(canvas);
		}
	}

	protected bool Open(IEntity owner)
	{
		if (m_bFailed)
			return false;
		m_bFailed = true;
		m_wRoot = GetGame().GetWorkspace().CreateWidgets(m_sLayout);
		if (m_wRoot)
		{
			m_wRT = RTTextureWidget.Cast(m_wRoot.FindAnyWidget("RTTexture0"));
			m_wCanvas = CanvasWidget.Cast(m_wRoot.FindAnyWidget("Canvas"));
		}
		Resource mesh = Resource.Load(m_sMesh);
		if (!m_wRT || !m_wCanvas || !mesh || !mesh.IsValid())
		{
			Print(string.Format("R3D_RadarWarningDisplayComponent: cannot load %1 or %2", m_sLayout, m_sMesh), LogLevel.WARNING);
			Close();
			return false;
		}
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		owner.GetWorldTransform(sp.Transform);
		m_Screen = GetGame().SpawnEntity(GenericEntity, owner.GetWorld(), sp);
		if (!m_Screen)
		{
			Close();
			m_bFailed = false;
			m_fNext = m_fTime + 5;	// try again later
			return false;
		}
		m_Screen.SetObject(mesh.GetResource().ToVObject(), string.Empty);
		m_Screen.SetFlags(EntityFlags.VISIBLE, false);
		owner.AddChild(m_Screen, -1, EAddChildFlags.AUTO_TRANSFORM);
		vector mat[4];
		Math3D.MatrixIdentity4(mat);
		m_Screen.SetLocalTransform(mat);
		m_Screen.Update();
		m_wRT.SetRenderTarget(m_Screen);
		m_bFailed = false;
		return true;
	}

	protected void Close()
	{
		// already deleted when it went with the aircraft
		bool there = m_Screen && !m_Screen.IsDeleted();
		if (m_wRT && there)
			m_wRT.RemoveRenderTarget(m_Screen);
		if (m_wRoot)
			m_wRoot.RemoveFromHierarchy();
		if (there)
			delete m_Screen;
		m_Screen = null;
		m_wRoot = null;
		m_wRT = null;
		m_wCanvas = null;
		m_aCommands.Clear();
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp() || !GetGame().InPlayMode() || !m_Face)
			return;
		m_sScreens.Split(" ", m_aScreens, true);
		if (m_sMesh.IsEmpty() && m_aScreens.IsEmpty())
			return;
		m_Receiver = R3D_RadarWarningReceiverComponent.Cast(owner.FindComponent(R3D_RadarWarningReceiverComponent));
		if (m_Receiver)
			SetEventMask(owner, EntityEvent.FRAME);
	}

	override void OnDelete(IEntity owner)
	{
		Close();
		super.OnDelete(owner);
	}
}
