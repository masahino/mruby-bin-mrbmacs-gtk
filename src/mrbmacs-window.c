#include <locale.h>
#include <stdio.h>
#include <string.h>
#include <gtk/gtk.h>
#ifdef MAC_INTEGRATION
#include <gtkosxapplication.h>
#endif

#include "mruby.h"
#include "mruby/class.h"
#include "mruby/data.h"
#include "mruby/variable.h"
#include "mruby/array.h"
#include "mruby/string.h"

#include <Scintilla.h>
#define PLAT_GTK 1
#include <ScintillaWidget.h>

#include "mrbmacs-frame.h"
#include "mrbmacs-cb.h"

int
edit_win_get_height(mrb_state *mrb, mrb_value edit_win)
{
  int font_height;
  mrb_value view;
  mrb_int height;

  height = mrb_fixnum(mrb_iv_get(mrb, edit_win, mrb_intern_cstr(mrb, "@height")));
  view = mrb_iv_get(mrb, edit_win, mrb_intern_cstr(mrb, "@sci"));
  font_height = mrb_int(mrb, mrb_funcall(mrb, view, "sci_text_height", 1, mrb_fixnum_value(1)));

  return font_height*height;
}

int edit_win_get_width(mrb_state *mrb, mrb_value edit_win)
{
  int font_width;
  mrb_value view;
  mrb_int width;

  width = mrb_fixnum(mrb_iv_get(mrb, edit_win, mrb_intern_cstr(mrb, "@width")));
  view = mrb_iv_get(mrb, edit_win, mrb_intern_cstr(mrb, "@sci"));
  font_width = mrb_int(mrb, mrb_funcall(mrb, view, "sci_text_width", 2,
      mrb_fixnum_value(STYLE_DEFAULT), mrb_str_new_lit(mrb, "A")));

  return font_width*(width+6);
}
mrb_value
mrb_mrbmacs_window_set_callback(mrb_state *mrb, mrb_value self)
{
  mrb_value view;

  view = mrb_iv_get(mrb, self, mrb_intern_cstr(mrb, "@sci"));
  g_signal_connect(G_OBJECT((GtkWidget *)DATA_PTR(view)),
    "sci-notify", G_CALLBACK(mrbmacs_sci_notify), NULL);

  return self;
}

mrb_value
mrb_mrbmacs_window_compute_area(mrb_state *mrb, mrb_value self)
{
  /* Sizing is handled by the GTK container, not by character-grid math. */
  return mrb_iv_get(mrb, self, mrb_intern_cstr(mrb, "@sci"));
}

/* Writes this pane's modeline. The label lives in the notebook page built by
   add_new_edit_win_with_tab, and its handle is kept on the window itself. */
mrb_value
mrb_mrbmacs_window_set_mode_text(mrb_state *mrb, mrb_value self)
{
  mrb_value label;
  char *mode_str;

  mrb_get_args(mrb, "z", &mode_str);
  label = mrb_iv_get(mrb, self, mrb_intern_cstr(mrb, "@mode_label"));
  if (mrb_cptr_p(label)) {
    gtk_label_set_text(GTK_LABEL((GtkWidget *)mrb_cptr(label)), mode_str);
  }
  return self;
}

/* Colours this pane's modeline. Scintilla packs colours as 0xBBGGRR, so the
   bytes are reversed on the way into a CSS #RRGGBB literal. */
mrb_value
mrb_mrbmacs_window_set_mode_colors(mrb_state *mrb, mrb_value self)
{
  mrb_value provider;
  mrb_int foreground, background;
  char css[128];

  mrb_get_args(mrb, "ii", &foreground, &background);
  provider = mrb_iv_get(mrb, self, mrb_intern_cstr(mrb, "@mode_css"));
  if (!mrb_cptr_p(provider)) {
    return self;
  }
  snprintf(css, sizeof(css),
    "label { color: #%02x%02x%02x; background-color: #%02x%02x%02x;"
    " padding: 2px 8px; }",
    (unsigned)(foreground & 0xff), (unsigned)((foreground >> 8) & 0xff),
    (unsigned)((foreground >> 16) & 0xff),
    (unsigned)(background & 0xff), (unsigned)((background >> 8) & 0xff),
    (unsigned)((background >> 16) & 0xff));
  gtk_css_provider_load_from_data(GTK_CSS_PROVIDER(mrb_cptr(provider)),
    css, -1, NULL);

  return self;
}

void
mrb_mrbmacs_gtk_window_init(mrb_state *mrb)
{
  struct RClass *mrbmacs_module, *edit_win; 

  mrbmacs_module = mrb_module_get(mrb, "Mrbmacs");

  edit_win = mrb_define_class_under(mrb, mrbmacs_module, "EditWindowGtk",
    mrb_class_get_under(mrb, mrbmacs_module, "EditWindow"));

  mrb_define_method(mrb, edit_win, "set_callback",
    mrb_mrbmacs_window_set_callback, MRB_ARGS_NONE());
  mrb_define_method(mrb, edit_win, "compute_area",
    mrb_mrbmacs_window_compute_area, MRB_ARGS_NONE());
  mrb_define_method(mrb, edit_win, "set_mode_text",
    mrb_mrbmacs_window_set_mode_text, MRB_ARGS_REQ(1));
  mrb_define_method(mrb, edit_win, "set_mode_colors",
    mrb_mrbmacs_window_set_mode_colors, MRB_ARGS_REQ(2));
}