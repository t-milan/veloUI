# Disabled widgets

```xml
<CheckBox id="chkProxy" text="Use a proxy" />
<StackPanel id="proxy" padding="0" enabled="false">
    <TextBox id="host" placeholder="Host" />
    <TextBox id="port" placeholder="Port" />
</StackPanel>
```

```cpp
auto* useProxy = window.getById<velo::CheckBox>("chkProxy");
useProxy->onChanged = [&window, useProxy] {
    window.getById<velo::Widget>("proxy")->setEnabled(useProxy->isChecked());
};
```

`enabled="false"` or `setEnabled(false)` disables a widget and everything
inside it. `isEnabled()` is false for a widget that is disabled itself or sits
inside a disabled one; enabling the panel again enables its contents, apart
from those disabled on their own. A disabled widget:

- takes no clicks, wheel or hover, and can't be focused: clicking it leaves the
  focus where it was, Tab skips it, and `setFocus()` returns false for it.
- lets go at once of a press or drag in progress, so a button that disables
  itself in its `onClick` doesn't stay pressed.
- loses the focus, if it has it, to the next tab stop (to nothing if there is
  none), before the window handles any more input.
- isn't clicked by Enter or Esc as the default or cancel button; the key then
  goes on to `Window::onKeyDown`.
- is skipped by the arrow keys in its radio group. If the group's checked
  button is disabled, Tab reaches the group at its first enabled button.
- doesn't scroll, if it is a scroll viewer; the wheel over it scrolls the
  scroll viewer around it.
- is drawn greyed out, in the theme's disabled colors (see [Themes](themes.md)).

Tabs can be disabled too (see [Tabs](tabs.md)), and so can menus and menu items
(see [Menus](menus.md)): a disabled top-level menu disables its items.

Custom widgets need nothing extra to take no input: a container only passes
mouse events on to its enabled children. A container that passes them on
itself, rather than through `Widget::handleEvent()`, should skip children that
aren't `isEnabled()`. `render()` checks `isEnabled()` to draw the disabled look.
