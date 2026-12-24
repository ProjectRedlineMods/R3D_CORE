//! Draws onto the face of a radar warning display, from the warnings the crew's machine has (R3D_RadarWarningSign).
//! Places are in face units: 0..1 to the right and 0..1 down from the top left corner of the face.
[BaseContainerProps()]
class R3D_RadarWarningFace
{
	static const float SIZE = 512;	// of the layout's canvas

	[Attribute("1", UIWidgets.EditBox, "Width of the face divided by its height", params: "0.01 100")]
	float m_fAspect;

	protected ref array<ref CanvasWidgetCommand> m_aCommands;

	//! signs: the most urgent first. time: seconds, for blinking
	void Draw(notnull array<ref CanvasWidgetCommand> commands, notnull array<ref R3D_RadarWarningSign> signs, float time)
	{
		m_aCommands = commands;
	}

	//! On and off, times a second
	protected static bool Blink(float time, float rate)
	{
		return Math.Repeat(time * rate, 1) < 0.5;
	}

	//! x, y, r: canvas units; r is measured down the face, so that a circle is round on it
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
			float r = Math.Lerp(m_fOuter - m_fSymbol, m_fInner, sign.m_fStrength) * SIZE;
			float x = SIZE * 0.5 + Math.Sin(a) * r / m_fAspect;
			float y = SIZE * 0.5 - Math.Cos(a) * r;
			float s = m_fSymbol * SIZE;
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
	SIDE,		//!< a source lies in the lamp's direction: from m_fFrom to m_fTo degrees right of the nose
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

//! A panel of lamps around the outline of an aircraft. The lamps of the most urgent source are bright, those of the others dim.
[BaseContainerProps()]
class R3D_RadarLampFace : R3D_RadarWarningFace
{
	[Attribute("", UIWidgets.Object, "Lamps")]
	protected ref array<ref R3D_RadarLamp> m_aLamps;

	[Attribute("0.35", UIWidgets.EditBox, "Brightness of the direction lamps of the less urgent sources", params: "0 1")]
	protected float m_fDim;

	override void Draw(notnull array<ref CanvasWidgetCommand> commands, notnull array<ref R3D_RadarWarningSign> signs, float time)
	{
		super.Draw(commands, signs, time);
		if (signs.IsEmpty() || !m_aLamps)
			return;
		foreach (R3D_RadarLamp lamp : m_aLamps)
		{
			float light = GetLight(lamp, signs, time);
			if (light <= 0)
				continue;
			Color c = Color.FromInt(lamp.m_Color.PackToInt());
			c.SetR(c.R() * light);
			c.SetG(c.G() * light);
			c.SetB(c.B() * light);
			int color = c.PackToInt();
			float x = lamp.m_vPlace[0] * SIZE;
			float y = lamp.m_vPlace[1] * SIZE;
			float w = lamp.m_vSize[0] * SIZE;
			float h = lamp.m_vSize[1] * SIZE;
			array<float> v = {x - w, y - h, x + w, y - h, x + w, y + h, x - w, y + h};
			if (lamp.m_bRound)
				v = Ring(x, y, h, 16);
			Fill(v, color);
		}
	}

	//! 0: dark, 1: bright
	protected float GetLight(R3D_RadarLamp lamp, array<ref R3D_RadarWarningSign> signs, float time)
	{
		R3D_RadarWarningSign worst = signs[0];
		bool lit;
		switch (lamp.m_eRule)
		{
			case R3D_ERadarLampRule.SIDE:
				foreach (int i, R3D_RadarWarningSign sign : signs)
				{
					if (!IsBetween(sign.m_fSide, lamp.m_fFrom, lamp.m_fTo))
						continue;
					if (i == 0)
						return 1;
					return m_fDim;
				}
				return 0;
			case R3D_ERadarLampRule.STRENGTH:
				lit = worst.m_fStrength >= lamp.m_fFrom;
				break;
			case R3D_ERadarLampRule.LEVEL:
				lit = worst.m_eLevel >= lamp.m_fFrom;
				break;
			case R3D_ERadarLampRule.LOCKED:
				lit = worst.m_eLevel >= R3D_ERadarWarning.LOCK && Blink(time, 4);
				break;
		}
		if (lit)
			return 1;
		return 0;
	}

	//! Angles in degrees; the range runs to the right from `from` to `to`
	static bool IsBetween(float angle, float from, float to)
	{
		return Math.Repeat(angle - from, 360) <= Math.Repeat(to - from, 360);
	}
}

[ComponentEditorProps(category: "R3D/Radar", description: "Cockpit display of the radar warning receiver")]
class R3D_RadarWarningDisplayComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Shows the warnings of the aircraft's R3D_RadarWarningReceiverComponent on an instrument of the cockpit. The aircraft mod
//! gives a thin face (m_sMesh) that lies just over the instrument, in the aircraft's model space, and says how it is drawn
//! (m_Face). The face is transparent: what is dark in the picture shows the instrument itself.
//! Visual only and local: it exists only while the local player is aboard, and is redrawn only while there is a warning.
class R3D_RadarWarningDisplayComponent : R3D_AircraftFrameComponent
{
	[Attribute("", UIWidgets.ResourceNamePicker, "Face over the instrument; its material must use \"$rendertarget\"", "xob")]
	protected ResourceName m_sMesh;

	[Attribute("{6A7D20F4C1E5C001}UI/layouts/Radar/R3D_RadarWarningDisplay.layout", UIWidgets.ResourceNamePicker, "Layout with an RTTextureWidget RTTexture0 and in it a CanvasWidget Canvas", "layout")]
	protected ResourceName m_sLayout;

	[Attribute("", UIWidgets.Object, "How the warnings are drawn")]
	protected ref R3D_RadarWarningFace m_Face;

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
		if (!m_wCanvas)
			return -1;
		return m_aCommands.Count();
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_fTime += timeSlice;
		if (m_fTime < m_fNext)
			return;
		m_fNext = m_fTime + STEP;
		if (!R3D_RadarWarningReceiverComponent.IsLocalPlayerAboard(owner))
		{
			Close();
			return;
		}
		if (!m_wCanvas && !Open(owner))
			return;
		array<ref R3D_RadarWarningSign> signs = m_Receiver.GetSigns();
		if (signs.IsEmpty() && m_aCommands.IsEmpty())
			return;
		m_aCommands.Clear();
		m_Face.Draw(m_aCommands, signs, m_fTime);
		m_wCanvas.SetDrawCommands(m_aCommands);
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
		if (m_wRT && m_Screen)
			m_wRT.RemoveRenderTarget(m_Screen);
		if (m_wRoot)
			m_wRoot.RemoveFromHierarchy();
		if (m_Screen)
			delete m_Screen;
		m_wRoot = null;
		m_wRT = null;
		m_wCanvas = null;
		m_aCommands.Clear();
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp() || !GetGame().InPlayMode() || !m_Face || m_sMesh.IsEmpty())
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
