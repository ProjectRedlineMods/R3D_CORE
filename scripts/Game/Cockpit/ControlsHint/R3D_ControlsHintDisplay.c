//! The popup of R3D_ControlsHintComponent on this player's screen (Arma Reforger). It sits on the HUD, so it takes no
//! mouse or keys and goes away with the HUD under a menu or the map. One at a time.
class R3D_ControlsHintDisplay
{
	protected static const ResourceName LAYOUT = "{27F348FAA502DE67}UI/layouts/ControlsHint/R3D_ControlsHint.layout";
	protected static const ResourceName LAYOUT_ROW = "{94CDFFD34600314D}UI/layouts/ControlsHint/R3D_ControlsHintRow.layout";
	protected static const ResourceName LAYOUT_KEY = "{31D0189A3E4A87F5}UI/layouts/ControlsHint/R3D_ControlsHintKey.layout";

	static const int SHOW_TIME = 20000;		// ms from the start of the fade in to the start of the fade out
	static const int CHECK_TIME = 250;		// ms between looks at the seat and the input device
	static const float FADE_IN = 3;			// 1/s
	static const float FADE_OUT = 1;		// 1/s
	static const int FADE_OUT_TIME = 1200;	// ms until the faded popup is removed
	static const int JOYSTICKS = 4;

	protected static ref R3D_ControlsHintDisplay s_Current;

	protected R3D_ControlsHintComponent m_Hint;
	protected Widget m_wRoot;
	protected Widget m_wPanel;
	protected Widget m_wRows;
	protected EInputDeviceType m_eDevice = EInputDeviceType.INVALID;
	protected bool m_bFading;
	protected ref SCR_InputButtonLayoutConfig m_ButtonStyles;	// the game's own button pictures

	//------------------------------------------------------------------------------------------------
	static void Show(notnull R3D_ControlsHintComponent hint)
	{
		Close();
		if (!hint.IsLocalPlayerFlying())
			return;
		R3D_ControlsHintDisplay display = new R3D_ControlsHintDisplay();
		if (display.Open(hint))
			s_Current = display;
	}

	//------------------------------------------------------------------------------------------------
	//! At once, without a fade
	static void Close()
	{
		if (!s_Current)
			return;
		s_Current.Remove();
		s_Current = null;
	}

	//------------------------------------------------------------------------------------------------
	static bool IsShown()
	{
		return s_Current && !s_Current.m_bFading;
	}

	//------------------------------------------------------------------------------------------------
	//! Also while it fades out
	static bool IsOnScreen()
	{
		return s_Current != null;
	}

	//------------------------------------------------------------------------------------------------
	protected bool Open(R3D_ControlsHintComponent hint)
	{
		SCR_HUDManagerComponent hud = SCR_HUDManagerComponent.Cast(GetGame().GetHUDManager());
		if (!hud)
			return false;
		m_wRoot = hud.CreateLayout(LAYOUT, EHudLayers.MEDIUM);
		if (!m_wRoot)
			return false;
		m_Hint = hint;
		m_wPanel = m_wRoot.FindAnyWidget("Panel");
		m_wRows = m_wRoot.FindAnyWidget("Rows");
		TextWidget title = TextWidget.Cast(m_wRoot.FindAnyWidget("Title"));
		if (!m_wPanel || !m_wRows || !title)
		{
			m_wRoot.RemoveFromHierarchy();
			return false;
		}
		title.SetText(hint.GetTitle());
		LoadButtonStyles();
		m_eDevice = FindDevice();
		FillRows();
		m_wPanel.SetOpacity(0);
		AnimateWidget.Opacity(m_wPanel, 1, FADE_IN);
		GetGame().GetCallqueue().CallLater(Check, CHECK_TIME, true);
		GetGame().GetCallqueue().CallLater(FadeOut, SHOW_TIME, false);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void Remove()
	{
		ScriptCallQueue queue = GetGame().GetCallqueue();
		queue.Remove(Check);
		queue.Remove(FadeOut);
		queue.Remove(Finish);
		if (m_wRoot)
			m_wRoot.RemoveFromHierarchy();
		m_wRoot = null;
	}

	//------------------------------------------------------------------------------------------------
	//! The player left the controls or the aircraft is gone: away with it. Another input device: its bindings.
	protected void Check()
	{
		if (!m_wRoot || !m_Hint || !m_Hint.IsLocalPlayerFlying())
		{
			FadeOut();
			return;
		}
		EInputDeviceType device = FindDevice();
		if (device == m_eDevice)
			return;
		m_eDevice = device;
		FillRows();
	}

	//------------------------------------------------------------------------------------------------
	protected void FadeOut()
	{
		if (m_bFading)
			return;
		m_bFading = true;
		ScriptCallQueue queue = GetGame().GetCallqueue();
		queue.Remove(Check);
		queue.Remove(FadeOut);
		if (m_wPanel)
			AnimateWidget.Opacity(m_wPanel, 0, FADE_OUT);
		queue.CallLater(Finish, FADE_OUT_TIME, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void Finish()
	{
		if (s_Current == this)
			Close();
		else
			Remove();
	}

	//------------------------------------------------------------------------------------------------
	//! GAMEPAD, JOYSTICK or KEYBOARD (with the mouse). A player with a joystick also touches the mouse to look around, so a
	//! stick that has moved and is bound to the elevator counts whatever was used last, except a gamepad.
	protected EInputDeviceType FindDevice()
	{
		InputManager input = GetGame().GetInputManager();
		EInputDeviceType last = input.GetLastUsedInputDevice();
		if (last == EInputDeviceType.GAMEPAD)
			return EInputDeviceType.GAMEPAD;
		bool joystick = last == EInputDeviceType.JOYSTICK;
		JoystickDeviceHandler joysticks = input.GetJoystickDeviceHandler();
		for (int i = 0; i < JOYSTICKS && !joystick && joysticks; i++)
			joystick = joysticks.IsJoystickConnected(i);
		if (joystick && !FindKeys("R3D_AirplaneElevators", "back", EInputDeviceType.JOYSTICK).IsEmpty())
			return EInputDeviceType.JOYSTICK;
		return EInputDeviceType.KEYBOARD;
	}

	//------------------------------------------------------------------------------------------------
	//! The alternatives an action is bound to on a device; each is one key, or a combination of keys held together
	protected array<ref array<string>> FindKeys(string action, string preset, EInputDeviceType device)
	{
		array<ref array<string>> result = {};
		if (!preset.IsEmpty())
		{
			if (device == EInputDeviceType.GAMEPAD)
				preset = "gamepad:" + preset;
			else if (device == EInputDeviceType.JOYSTICK)
				preset = "joystick:" + preset;
		}
		array<string> stack = {};
		array<BaseContainer> filters = {};
		if (!GetGame().GetInputManager().GetActionKeybinding(action, stack, filters, device, preset))
			return result;
		int index = stack.Count() - 1;
		array<ref array<string>> found = ReadStack(stack, index);
		foreach (array<string> combo : found)
		{
			bool bound = !combo.IsEmpty();
			foreach (string key : combo)
			{
				if (key.IsEmpty() || key.Contains("placeholder"))
					bound = false;
			}
			if (bound)
				result.Insert(combo);
		}
		return result;
	}

	//------------------------------------------------------------------------------------------------
	//! The game gives a binding as a binary tree, read from the end: '|' is either of the next two, '+' both together
	protected array<ref array<string>> ReadStack(notnull array<string> stack, inout int index)
	{
		array<ref array<string>> result = {};
		if (index < 0)
			return result;
		string item = stack[index];
		index--;
		if (item != "|" && item != "+")
		{
			array<string> single = {item};
			result.Insert(single);
			return result;
		}
		array<ref array<string>> first = ReadStack(stack, index);
		array<ref array<string>> second = ReadStack(stack, index);
		if (item == "|")
		{
			foreach (array<string> a : first)
				result.Insert(a);
			foreach (array<string> b : second)
				result.Insert(b);
			return result;
		}
		foreach (array<string> left : first)
		{
			foreach (array<string> right : second)
			{
				array<string> both = {};
				both.Copy(left);
				both.InsertAll(right);
				result.Insert(both);
			}
		}
		return result;
	}

	//------------------------------------------------------------------------------------------------
	protected void FillRows()
	{
		while (m_wRows.GetChildren())
			m_wRows.GetChildren().RemoveFromHierarchy();
		array<ref R3D_ControlsHintRow> rows = {};
		m_Hint.GetRows(rows);
		foreach (R3D_ControlsHintRow row : rows)
		{
			Widget line = GetGame().GetWorkspace().CreateWidgets(LAYOUT_ROW, m_wRows);
			if (!line)
				return;
			TextWidget label = TextWidget.Cast(line.FindAnyWidget("Label"));
			if (label)
				label.SetText(row.m_sLabel);
			Widget keys = line.FindAnyWidget("Keys");
			if (!keys || FillKeys(row, keys, m_eDevice))
				continue;
			// not set on the stick: most players keep such controls on the keyboard
			if (m_eDevice != EInputDeviceType.JOYSTICK || !FillKeys(row, keys, EInputDeviceType.KEYBOARD))
				AddPlainText(keys, "Not set");
		}
	}

	//------------------------------------------------------------------------------------------------
	//! False when nothing is bound
	protected bool FillKeys(notnull R3D_ControlsHintRow row, notnull Widget parent, EInputDeviceType device)
	{
		if (device == EInputDeviceType.JOYSTICK && row.m_Lever)
		{
			array<ref array<string>> lever = FindKeys(row.m_Lever.m_sAction, row.m_Lever.m_sPreset, device);
			if (!lever.IsEmpty())
			{
				AddCombo(parent, lever[0]);
				return true;
			}
		}

		if (FillAll(row.m_aDirectKeys, parent, device) || FillAll(row.m_aWheelKeys, parent, device))
			return true;

		array<string> held;
		if (row.m_Modifier)
		{
			array<ref array<string>> modifiers = FindKeys(row.m_Modifier.m_sAction, row.m_Modifier.m_sPreset, device);
			if (modifiers.IsEmpty())
				return false;	// the keys alone would not do it
			held = modifiers[0];
		}

		// the mouse moves the stick only with the game's setting "mouse control in aircraft" (its own actions)
		bool mouse = device == EInputDeviceType.KEYBOARD && !row.m_sMouseAxis.IsEmpty() && CharacterControllerComponent.GetMouseControlAircraft();
		array<ref array<string>> shown = {};
		foreach (R3D_ControlsHintKey key : row.m_aKeys)
		{
			if (!key)
				continue;
			array<string> pick;
			foreach (array<string> combo : FindKeys(key.m_sAction, key.m_sPreset, device))
			{
				if (combo.Count() == 1 && IsMouseMovement(combo[0]))
				{
					if (!row.m_sMouseAxis.IsEmpty() && combo[0].StartsWith(row.m_sMouseAxis))
						mouse = true;
				}
				else if (!pick)
					pick = combo;
			}
			if (pick)
				shown.Insert(pick);
		}
		if (held && !shown.IsEmpty())
		{
			AddCombo(parent, held);
			AddPlainText(parent, "+");
		}
		if (!AddStick(parent, shown))
		{
			foreach (array<string> bound : shown)
				AddCombo(parent, bound);
		}
		if (mouse)
		{
			if (!shown.IsEmpty())
				AddPlainText(parent, "or");
			AddKey(parent, row.m_sMouseAxis);
		}
		return mouse || !shown.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	//! Shows these keys only if every one of them is bound. Keys held in all of them are shown once: Alt + up, down
	protected bool FillAll(array<ref R3D_ControlsHintKey> keys, notnull Widget parent, EInputDeviceType device)
	{
		if (!keys || keys.IsEmpty())
			return false;
		array<ref array<string>> combos = {};
		foreach (R3D_ControlsHintKey key : keys)
		{
			array<ref array<string>> found = FindKeys(key.m_sAction, key.m_sPreset, device);
			if (found.IsEmpty())
				return false;
			combos.Insert(found[0]);
		}
		foreach (int i, array<string> combo : combos)
		{
			if (i > 0 && combo.Count() == 2 && combos[0].Count() == 2 && combo[0] == combos[0][0])
				AddKey(parent, combo[1]);
			else
				AddCombo(parent, combo);
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Both directions of one gamepad stick have the same picture: show it once and name the directions
	protected bool AddStick(notnull Widget parent, notnull array<ref array<string>> combos)
	{
		if (combos.Count() != 2 || combos[0].Count() != 1 || combos[1].Count() != 1)
			return false;
		string first = GetStickDirection(combos[0][0]);
		string second = GetStickDirection(combos[1][0]);
		if (first.IsEmpty() || second.IsEmpty())
			return false;
		AddKey(parent, combos[0][0]);
		AddPlainText(parent, first + " / " + second);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected string GetStickDirection(string key)
	{
		if (key.EndsWith("_thumb_vertical+"))
			return "up";
		if (key.EndsWith("_thumb_vertical-"))
			return "down";
		if (key.EndsWith("_thumb_horizontal+"))
			return "right";
		if (key.EndsWith("_thumb_horizontal-"))
			return "left";
		return "";
	}

	//------------------------------------------------------------------------------------------------
	//! Moving the mouse, not a button or the wheel. It has a sign of its own at the end of a row, never a key's place.
	protected bool IsMouseMovement(string key)
	{
		return key.StartsWith("mouse:x_") || key.StartsWith("mouse:y_");
	}

	//------------------------------------------------------------------------------------------------
	protected void AddCombo(notnull Widget parent, notnull array<string> combo)
	{
		foreach (int i, string key : combo)
		{
			if (i > 0)
				AddPlainText(parent, "+");
			AddKey(parent, key);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Text without a key cap
	protected void AddPlainText(notnull Widget parent, string text)
	{
		Widget root = GetGame().GetWorkspace().CreateWidgets(LAYOUT_KEY, parent);
		if (!root)
			return;
		root.FindAnyWidget("Cap").SetVisible(false);
		TextWidget label = TextWidget.Cast(root.FindAnyWidget("Text"));
		label.SetText(text);
		label.SetColor(new Color(0.35, 0.37, 0.4, 1));
		AlignableSlot.SetPadding(label, 0, 0, 0, 0);
	}

	//------------------------------------------------------------------------------------------------
	//! A key as a light cap with its name, or the game's own picture for mouse, gamepad and hat
	protected void AddKey(notnull Widget parent, string key)
	{
		Widget root = GetGame().GetWorkspace().CreateWidgets(LAYOUT_KEY, parent);
		if (!root)
			return;
		Widget cap = root.FindAnyWidget("Cap");
		TextWidget label = TextWidget.Cast(root.FindAnyWidget("Text"));

		string text = GetJoystickText(key);
		if (text.IsEmpty())
			text = GetClearText(key);
		BaseContainer data;
		if (text.IsEmpty())
			data = FindButton(key);
		if (data)
		{
			SCR_EButtonSize type;
			array<ref SCR_ButtonTexture> textures = {};
			data.Get("m_eType", type);
			data.Get("m_aTextures", textures);
			if (textures && !textures.IsEmpty() && ShowPicture(root, type, textures))
			{
				label.SetVisible(false);
				cap.SetVisible(!IsPictureWithBody(type));
				return;
			}
			data.Get("m_sText", text);
		}
		if (text.IsEmpty())
		{
			// a key the game has no name for: its code without the device
			int colon = key.IndexOf(":");
			text = key.Substring(colon + 1, key.Length() - colon - 1);
			text.Replace("KC_", "");
			text.ToUpper();
		}
		label.SetText(text);
	}

	//------------------------------------------------------------------------------------------------
	//! "joystick1:axis2+" as "AXIS 2+", with the numbers of the game's own binding menu. Empty for the hat and other devices.
	protected string GetJoystickText(string key)
	{
		if (!key.StartsWith("joystick"))
			return "";
		int colon = key.IndexOf(":");
		string part = key.Substring(colon + 1, key.Length() - colon - 1);
		if (part.StartsWith("axis"))
			return "AXIS " + part.Substring(4, part.Length() - 4);
		if (part.StartsWith("button"))
			return "BUTTON " + part.Substring(6, part.Length() - 6);
		return "";
	}

	//------------------------------------------------------------------------------------------------
	//! The game shows round brackets for the square ones, and an arrow for backspace that looks like the left arrow key
	protected string GetClearText(string key)
	{
		if (key == "keyboard:KC_BACK")
			return "BACKSPACE";
		if (key == "keyboard:KC_LBRACKET")
			return "[";
		if (key == "keyboard:KC_RBRACKET")
			return "]";
		return "";
	}

	//------------------------------------------------------------------------------------------------
	protected BaseContainer FindButton(string key)
	{
		if (key.StartsWith("joystick"))
		{
			// the game names the parts of the first joystick only
			int colon = key.IndexOf(":");
			key = "joystick0" + key.Substring(colon, key.Length() - colon);
		}
		BaseContainer mapping = GetGame().GetInputManager().GetKeyUIMapping(key);
		if (!mapping)
			return null;
		return mapping.GetObject("Data");
	}

	//------------------------------------------------------------------------------------------------
	//! Mouse and gamepad pictures come in two parts, the shape of the button and what is on it
	protected bool IsPictureWithBody(SCR_EButtonSize type)
	{
		return type >= SCR_EButtonSize.MOUSE;
	}

	//------------------------------------------------------------------------------------------------
	protected bool ShowPicture(notnull Widget root, SCR_EButtonSize type, notnull array<ref SCR_ButtonTexture> textures)
	{
		if (!m_ButtonStyles)
			return false;
		SCR_InputButtonStyle style = m_ButtonStyles.GetButtonSize(type);
		if (!style)
			return false;

		if (IsPictureWithBody(type))
		{
			ImageWidget body = ImageWidget.Cast(root.FindAnyWidget("Body"));
			if (!body.LoadImageFromSet(0, style.m_sImageSet, style.m_sKeyBackground))
				return false;
			body.SetColor(new Color(0.86, 0.88, 0.9, 1));
			body.SetVisible(true);
		}

		Color color = new Color(0.01, 0.012, 0.015, 1);
		if (type == SCR_EButtonSize.MOUSE)
			color = new Color(0.62, 0.018, 0.018, 1);	// the pressed button stands out on the mouse
		bool shown;
		for (int i = 0; i < 2 && i < textures.Count(); i++)
		{
			ImageWidget icon = ImageWidget.Cast(root.FindAnyWidget("Icon" + i));
			if (!icon || !icon.LoadImageFromSet(0, style.m_sImageSet, textures[i].m_sTexture))
				continue;
			icon.SetColor(color);
			icon.SetVisible(true);
			shown = true;
		}
		return shown;
	}

	//------------------------------------------------------------------------------------------------
	protected void LoadButtonStyles()
	{
		ResourceName path;
		BaseContainer settings = GameProject.GetModuleConfig("ChimeraGlobalConfig");
		if (!settings || !settings.Get("InputButtonLayoutConfig", path))
			return;
		Resource resource = BaseContainerTools.LoadContainer(path);
		if (resource && resource.IsValid())
			m_ButtonStyles = SCR_InputButtonLayoutConfig.Cast(BaseContainerTools.CreateInstanceFromContainer(resource.GetResource().ToBaseContainer()));
	}
}
