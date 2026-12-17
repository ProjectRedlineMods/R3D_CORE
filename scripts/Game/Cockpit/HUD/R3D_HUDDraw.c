//------------------------------------------------------------------------------------------------
//! Drawing context of one HUD frame, handed to every R3D_HUDSymbol.
//! The HUD is collimated: symbols are placed as directions, not as points on the glass, and projected from the
//! camera onto the screen, so they stay on the outside world when the head moves. Two kinds of direction:
//!   Glass(az, el)     fixed to the aircraft: az right, el up, degrees from the boresight (tapes, dials, text)
//!   World(dAz, el)    conformal: az from the aircraft's horizontal heading, el above the true horizon (horizon, ladder)
//! Sizes are in degrees too: Off() moves a screen point along the glass axes by degrees, Deg() converts to units.
//! Everything drawn is clipped to the HUD's visible window (combiner as seen from the eye, inside the total field).
class R3D_HUDDraw
{
	IEntity m_Owner;
	R3D_AircraftFlightData m_Data;
	BaseWorld m_World;
	WorkspaceWidget m_Workspace;
	R3D_HUDUnit m_Unit;

	int m_iColor;				//!< ARGB, alpha already scaled by brightness and eyebox fade
	float m_fLineWidth;			//!< units
	float m_fPPU = 1;			//!< canvas pixels per unit
	float m_fPPD;				//!< units per degree at the boresight
	vector m_vCamPos;
	vector m_vCamDir;
	vector m_vBore;				//!< boresight on screen, units
	vector m_vRight;			//!< screen direction of the glass's right (unit vector)
	vector m_vUp;				//!< screen direction of the glass's up (unit vector)
	vector m_vFwdH;				//!< aircraft forward, horizontal, world
	float m_fYaw;				//!< symbology yaw from the nose, degrees right (R3D_HUDUnit.m_fSymbolYaw)
	float m_fPitch;				//!< symbology pitch from the nose, degrees up (R3D_HUDUnit.m_fSymbolPitch)
	bool m_bGlassTurn;			//!< the glass bone's pose below applies (R3D_HUDUnit.m_sGlassBone)
	vector m_aGlass[4];			//!< glass bone, model space: turned model axes and the pivot
	ref array<float> m_aClip = {};	//!< visible window: convex polygon x0,y0,x1,y1,... in units
	protected float m_fClipSign = 1;
	ref array<ref CanvasWidgetCommand> m_aCommands = {};

	//------------------------------------------------------------------------------------------------
	//! World direction fixed to the aircraft: az degrees right, el degrees up from the boresight
	vector BodyDir(float az, float el)
	{
		float ce = Math.Cos(el * Math.DEG2RAD);
		vector local = Vector(Math.Sin(az * Math.DEG2RAD) * ce, Math.Sin(el * Math.DEG2RAD), Math.Cos(az * Math.DEG2RAD) * ce);
		return m_Owner.VectorToParent(local);
	}

	//! Conformal world direction: dAz degrees right of the aircraft's horizontal heading, el degrees above the horizon
	vector WorldDir(float dAz, float el)
	{
		float c = Math.Cos(dAz * Math.DEG2RAD);
		float s = Math.Sin(dAz * Math.DEG2RAD);
		vector h = Vector(m_vFwdH[0] * c + m_vFwdH[2] * s, 0, m_vFwdH[2] * c - m_vFwdH[0] * s);
		return h * Math.Cos(el * Math.DEG2RAD) + vector.Up * Math.Sin(el * Math.DEG2RAD);
	}

	//------------------------------------------------------------------------------------------------
	//! Screen position (units) of a world direction seen at infinity; false when it is behind the camera
	bool Proj(vector dir, out vector p)
	{
		if (m_fYaw != 0)
			dir = Yawed(dir);
		if (m_fPitch != 0)
			dir = Pitched(dir);
		if (m_bGlassTurn)
			dir = m_Owner.VectorToParent(GlassVector(m_Owner.VectorToLocal(dir)));
		if (vector.Dot(dir, m_vCamDir) < 0.1)
			return false;
		p = m_Workspace.ProjWorldToScreenNative(m_vCamPos + dir * 5000, m_World) / m_fPPU;
		p[2] = 0;
		return true;
	}

	//! World direction turned m_fYaw degrees right about the aircraft's vertical axis
	vector Yawed(vector dir)
	{
		vector l = m_Owner.VectorToLocal(dir);
		float c = Math.Cos(m_fYaw * Math.DEG2RAD);
		float s = Math.Sin(m_fYaw * Math.DEG2RAD);
		return m_Owner.VectorToParent(Vector(l[0] * c + l[2] * s, l[1], l[2] * c - l[0] * s));
	}

	//! World direction turned m_fPitch degrees up about the aircraft's lateral axis
	vector Pitched(vector dir)
	{
		vector l = m_Owner.VectorToLocal(dir);
		float c = Math.Cos(m_fPitch * Math.DEG2RAD);
		float s = Math.Sin(m_fPitch * Math.DEG2RAD);
		return m_Owner.VectorToParent(Vector(l[0], l[1] * c + l[2] * s, l[2] * c - l[1] * s));
	}

	//! Model-space direction turned with the glass (identity when it is deployed)
	vector GlassVector(vector v)
	{
		if (!m_bGlassTurn)
			return v;
		return m_aGlass[0] * v[0] + m_aGlass[1] * v[1] + m_aGlass[2] * v[2];
	}

	//! Model-space point of the deployed glass moved with it, about the bone's pivot
	vector GlassPoint(vector p)
	{
		if (!m_bGlassTurn)
			return p;
		return m_aGlass[3] + GlassVector(p - m_aGlass[3]);
	}

	//! Screen position of a direction fixed to the aircraft (see BodyDir)
	vector Glass(float az, float el)
	{
		vector p;
		Proj(BodyDir(az, el), p);
		return p;
	}

	//! Screen point moved dx degrees along the glass's right and dy degrees along its up
	vector Off(vector p, float dx, float dy)
	{
		return p + m_vRight * (dx * m_fPPD) + m_vUp * (dy * m_fPPD);
	}

	//! Degrees to units
	float Deg(float degrees)
	{
		return degrees * m_fPPD;
	}

	//------------------------------------------------------------------------------------------------
	//! Sets the visible window (convex polygon, any winding)
	void SetClip(array<float> poly)
	{
		m_aClip.Copy(poly);
		float area;
		int n = poly.Count() / 2;
		for (int i = 0; i < n; i++)
		{
			int j = (i + 1) % n;
			area += poly[i * 2] * poly[j * 2 + 1] - poly[j * 2] * poly[i * 2 + 1];
		}
		m_fClipSign = 1;
		if (area < 0)
			m_fClipSign = -1;
	}

	//! True when the point is inside the visible window
	bool Inside(vector p)
	{
		int n = m_aClip.Count() / 2;
		if (n < 3)
			return false;
		for (int i = 0; i < n; i++)
		{
			int j = (i + 1) % n;
			float ax = m_aClip[i * 2];
			float ay = m_aClip[i * 2 + 1];
			float ex = m_aClip[j * 2] - ax;
			float ey = m_aClip[j * 2 + 1] - ay;
			if (m_fClipSign * (ex * (p[1] - ay) - ey * (p[0] - ax)) < 0)
				return false;
		}
		return true;
	}

	//! Clips segment a-b to the visible window (Cyrus-Beck); false when nothing is left. t0/t1: kept part
	bool ClipSegment(vector a, vector b, out vector ca, out vector cb, out float t0, out float t1)
	{
		int n = m_aClip.Count() / 2;
		if (n < 3)
			return false;
		t0 = 0;
		t1 = 1;
		vector d = b - a;
		for (int i = 0; i < n; i++)
		{
			int j = (i + 1) % n;
			float ax = m_aClip[i * 2];
			float ay = m_aClip[i * 2 + 1];
			float ex = m_aClip[j * 2] - ax;
			float ey = m_aClip[j * 2 + 1] - ay;
			float num = m_fClipSign * (ex * (a[1] - ay) - ey * (a[0] - ax));
			float den = m_fClipSign * (ex * d[1] - ey * d[0]);
			if (Math.AbsFloat(den) < 0.000001)
			{
				if (num < 0)
					return false;
				continue;
			}
			float t = -num / den;
			if (den > 0)
				t0 = Math.Max(t0, t);
			else
				t1 = Math.Min(t1, t);
			if (t0 > t1)
				return false;
		}
		ca = a + d * t0;
		cb = a + d * t1;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Polyline through screen points (units), clipped to the window
	void Line(array<vector> pts, bool closed = false)
	{
		int n = pts.Count();
		if (n < 2)
			return;
		int segs = n - 1;
		if (closed)
			segs = n;
		array<float> run = {};
		for (int i = 0; i < segs; i++)
		{
			vector a = pts[i];
			vector b = pts[(i + 1) % n];
			vector ca, cb;
			float t0, t1;
			if (!ClipSegment(a, b, ca, cb, t0, t1))
			{
				Flush(run);
				continue;
			}
			if (run.IsEmpty() || t0 > 0)
			{
				Flush(run);
				run.Insert(ca[0]);
				run.Insert(ca[1]);
			}
			run.Insert(cb[0]);
			run.Insert(cb[1]);
			if (t1 < 1)
				Flush(run);
		}
		Flush(run);
	}

	//! One straight line between two screen points
	void Seg(vector a, vector b)
	{
		array<vector> pts = {a, b};
		Line(pts);
	}

	//! Circle around a screen point, radius in degrees
	void Circle(vector c, float radiusDeg, int segments = 20)
	{
		array<vector> pts = {};
		for (int i = 0; i < segments; i++)
		{
			float a = Math.PI2 * i / segments;
			pts.Insert(Off(c, Math.Cos(a) * radiusDeg, Math.Sin(a) * radiusDeg));
		}
		Line(pts, true);
	}

	//! Text centred vertically on p; align 0 left, 1 centre, 2 right of p; size is the letter height in degrees.
	//! Drawn only when the whole text box is inside the window. Cyrillic capitals (which the canvas font lacks) are
	//! drawn as strokes (see Glyph); other characters with the canvas font.
	void Text(string text, vector p, float sizeDeg, int align = 1)
	{
		float size = Deg(sizeDeg);
		// characters: one byte each, or a two byte UTF-8 Cyrillic letter
		array<string> chars = {};
		array<int> codes = {};
		int n = text.Length();
		for (int i = 0; i < n; i++)
		{
			int b = Byte(text, i);
			if ((b == 0xD0 || b == 0xD1) && i + 1 < n)
			{
				codes.Insert(b * 256 + Byte(text, i + 1));
				chars.Insert("");
				i++;
				continue;
			}
			codes.Insert(b);
			chars.Insert(text.Get(i));
		}
		float advance = size * 0.6;
		float width = codes.Count() * advance;
		vector topLeft = p + m_vUp * (size * 0.5);
		if (align == 1)
			topLeft = topLeft - m_vRight * (width * 0.5);
		else if (align == 2)
			topLeft = topLeft - m_vRight * width;
		vector topRight = topLeft + m_vRight * width;
		vector down = -m_vUp * size;
		if (!Inside(topLeft) || !Inside(topRight) || !Inside(topLeft + down) || !Inside(topRight + down))
			return;
		float rotation = Math.Atan2(m_vRight[1], m_vRight[0]) * Math.RAD2DEG;
		string run;
		vector runStart = topLeft;
		foreach (int k, int code : codes)
		{
			vector at = topLeft + m_vRight * (advance * k);
			if (code < 256)
			{
				if (run.IsEmpty())
					runStart = at;
				run += chars[k];
				continue;
			}
			TextRun(run, runStart, size, rotation);
			run = "";
			Glyph(code, at, size);
		}
		TextRun(run, runStart, size, rotation);
	}

	protected void TextRun(string run, vector topLeft, float size, float rotation)
	{
		if (run.IsEmpty())
			return;
		TextDrawCommand cmd = new TextDrawCommand();
		cmd.m_iColor = m_iColor;
		cmd.m_Position = topLeft;
		cmd.m_sText = run;
		cmd.m_fSize = size;
		cmd.m_iFontPropertiesId = 0;
		cmd.m_fRotation = rotation;
		m_aCommands.Insert(cmd);
	}

	//! Byte i of a string, 0-255
	static int Byte(string s, int i)
	{
		int b = s.Get(i).ToAscii();
		if (b < 0)
			b += 256;
		return b;
	}

	//! Strokes of the Cyrillic capitals HUD labels use, by UTF-8 code (lead byte x 256 + second byte): polylines in a
	//! letter box x 0..1 (left to right), y 0..1 (top to bottom), separated by -1
	protected static ref map<int, string> s_mGlyphs;
	protected static ref map<int, ref array<float>> s_mStrokes = new map<int, ref array<float>>();	// parsed s_mGlyphs

	protected static array<float> GlyphStrokes(int code)
	{
		if (!s_mGlyphs)
		{
			s_mGlyphs = new map<int, string>();
			s_mGlyphs.Insert(0xD090, "0 1 0.5 0 1 1 -1 0.2 0.62 0.8 0.62");				// А
			s_mGlyphs.Insert(0xD092, "0 0 0 1 0.75 1 1 0.75 0.75 0.5 0 0.5 -1 0 0 0.7 0 0.9 0.25 0.7 0.5");	// В
			s_mGlyphs.Insert(0xD093, "1 0 0 0 0 1");										// Г
			s_mGlyphs.Insert(0xD094, "0 1.15 0 1 1 1 1 1.15 -1 0.15 1 0.35 0 0.75 0 0.85 1");	// Д
			s_mGlyphs.Insert(0xD095, "1 0 0 0 0 1 1 1 -1 0 0.5 0.8 0.5");					// Е
			s_mGlyphs.Insert(0xD097, "0 0.1 0.2 0 0.8 0 1 0.2 0.8 0.5 0.3 0.5 -1 0.8 0.5 1 0.75 0.8 1 0.2 1 0 0.9");	// З
			s_mGlyphs.Insert(0xD098, "0 0 0 1 1 0 1 1");								// И
			s_mGlyphs.Insert(0xD09A, "0 0 0 1 -1 1 0 0 0.5 1 1");							// К
			s_mGlyphs.Insert(0xD09B, "0 1 0.35 0 1 0 1 1");								// Л
			s_mGlyphs.Insert(0xD09C, "0 1 0 0 0.5 0.6 1 0 1 1");							// М
			s_mGlyphs.Insert(0xD09D, "0 0 0 1 -1 1 0 1 1 -1 0 0.5 1 0.5");					// Н
			s_mGlyphs.Insert(0xD09E, "0.25 0 0.75 0 1 0.25 1 0.75 0.75 1 0.25 1 0 0.75 0 0.25 0.25 0");	// О
			s_mGlyphs.Insert(0xD09F, "0 1 0 0 1 0 1 1");								// П
			s_mGlyphs.Insert(0xD0A0, "0 1 0 0 0.8 0 1 0.2 1 0.35 0.8 0.55 0 0.55");				// Р
			s_mGlyphs.Insert(0xD0A1, "1 0.15 0.8 0 0.25 0 0 0.25 0 0.75 0.25 1 0.8 1 1 0.85");		// С
			s_mGlyphs.Insert(0xD0A2, "0 0 1 0 -1 0.5 0 0.5 1");							// Т
			s_mGlyphs.Insert(0xD0A3, "0 0 0.5 0.6 -1 1 0 0.2 1");							// У
			s_mGlyphs.Insert(0xD0A5, "0 0 1 1 -1 1 0 0 1");								// Х
			s_mGlyphs.Insert(0xD0A6, "0 0 0 1 0.9 1 0.9 0 -1 0.9 1 1.1 1 1.1 1.2");				// Ц
			s_mGlyphs.Insert(0xD0A8, "0 0 0 1 1 1 1 0 -1 0.5 0 0.5 1");						// Ш
		}
		// parsed once per letter, not at every draw of it (callers only read the array)
		array<float> strokes;
		if (s_mStrokes.Find(code, strokes))
			return strokes;
		string def;
		if (!s_mGlyphs.Find(code, def))
			return null;
		array<string> parts = {};
		def.Split(" ", parts, true);
		strokes = {};
		foreach (string part : parts)
			strokes.Insert(part.ToFloat());
		s_mStrokes.Insert(code, strokes);
		return strokes;
	}

	//! One stroke drawn letter in a box of height size (units) and width 0.6 size, top left at topLeft; an empty box for
	//! a letter without strokes
	protected void Glyph(int code, vector topLeft, float size)
	{
		array<float> strokes = GlyphStrokes(code);
		if (!strokes)
			strokes = {0, 0, 1, 0, 1, 1, 0, 1, 0, 0};
		float w = size * 0.48;
		vector origin = topLeft + m_vRight * (size * 0.06);
		array<vector> pts = {};
		for (int i = 0; i + 1 < strokes.Count(); i += 2)
		{
			if (strokes[i] < 0)
			{
				Line(pts);
				pts.Clear();
				i--;	// the separator is one value
				continue;
			}
			pts.Insert(origin + m_vRight * (strokes[i] * w) - m_vUp * (strokes[i + 1] * size));
		}
		Line(pts);
	}

	//------------------------------------------------------------------------------------------------
	protected void Flush(array<float> run)
	{
		if (run.Count() >= 4)
		{
			LineDrawCommand cmd = new LineDrawCommand();
			cmd.m_iColor = m_iColor;
			cmd.m_fWidth = m_fLineWidth;
			cmd.m_Vertices = {};
			cmd.m_Vertices.Copy(run);
			m_aCommands.Insert(cmd);
		}
		run.Clear();
	}

	//------------------------------------------------------------------------------------------------
	//! Clips convex polygon `poly` (x,y pairs) by convex polygon `by` (Sutherland-Hodgman); result in `poly`
	static void ClipPolygon(array<float> poly, array<float> by)
	{
		int m = by.Count() / 2;
		float area;
		for (int k = 0; k < m; k++)
		{
			int k2 = (k + 1) % m;
			area += by[k * 2] * by[k2 * 2 + 1] - by[k2 * 2] * by[k * 2 + 1];
		}
		float sign = 1;
		if (area < 0)
			sign = -1;

		for (int e = 0; e < m && poly.Count() >= 6; e++)
		{
			int e2 = (e + 1) % m;
			float ax = by[e * 2];
			float ay = by[e * 2 + 1];
			float ex = by[e2 * 2] - ax;
			float ey = by[e2 * 2 + 1] - ay;
			array<float> input = {};
			input.Copy(poly);
			poly.Clear();
			int n = input.Count() / 2;
			for (int i = 0; i < n; i++)
			{
				int j = (i + 1) % n;
				float px = input[i * 2];
				float py = input[i * 2 + 1];
				float qx = input[j * 2];
				float qy = input[j * 2 + 1];
				float sp = sign * (ex * (py - ay) - ey * (px - ax));
				float sq = sign * (ex * (qy - ay) - ey * (qx - ax));
				if (sp >= 0)
				{
					poly.Insert(px);
					poly.Insert(py);
				}
				if ((sp >= 0) != (sq >= 0))
				{
					float t = sp / (sp - sq);
					poly.Insert(px + (qx - px) * t);
					poly.Insert(py + (qy - py) * t);
				}
			}
		}
	}
}
