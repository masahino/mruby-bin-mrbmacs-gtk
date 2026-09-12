#include <locale.h>
#include <string.h>
#include <gtk/gtk.h>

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

/* Widget stored on a pane by build_pane_box: the vertical box holding the
   Scintilla view and that pane's modeline. It is what the layout tree moves
   around; the view itself never changes parent. */
static GtkWidget *
pane_box_of(mrb_state *mrb, mrb_value pane)
{
  mrb_value box = mrb_iv_get(mrb, pane, mrb_intern_cstr(mrb, "@pane_box"));

  return mrb_cptr_p(box) ? (GtkWidget *)mrb_cptr(box) : NULL;
}

/* Adds +child+ to +parent+ so that it takes the available space. The layout
   root is a GtkBox, whose gtk_container_add would not expand the child. */
static void
layout_attach(GtkWidget *parent, GtkWidget *child)
{
  if (GTK_IS_BOX(parent)) {
    gtk_box_pack_start(GTK_BOX(parent), child, TRUE, TRUE, 0);
  } else {
    gtk_container_add(GTK_CONTAINER(parent), child);
  }
}

/* Puts +child+ back into +paned+ on the side +first+ names.

   resize is TRUE so both panes share the space when the frame is resized, and
   shrink is FALSE so the divider stops at a pane's minimum size instead of
   allocating less than that and clipping the margins away. */
static void
paned_attach(GtkWidget *paned, GtkWidget *child, gboolean first)
{
  if (first) {
    gtk_paned_pack1(GTK_PANED(paned), child, TRUE, FALSE);
  } else {
    gtk_paned_pack2(GTK_PANED(paned), child, TRUE, FALSE);
  }
}

/* A pane is the Scintilla view with its own modeline underneath, so every
   window carries the modeline of the buffer it shows, as the terminal and
   Cocoa frontends do. */
static GtkWidget *
build_pane_box(mrb_state *mrb, mrb_value edit_win)
{
  mrb_value view;
  GtkWidget *pane_box, *mode_label;
  GtkCssProvider *mode_css;

  view = mrb_funcall(mrb, edit_win, "sci", 0);

  pane_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_box_pack_start(GTK_BOX(pane_box), (GtkWidget *)DATA_PTR(view), TRUE, TRUE, 0);

  mode_label = gtk_label_new("");
  /* The label spans the whole row so that its background colours the modeline
     and not just the run of text; the text is left aligned inside it. All the
     spacing is CSS padding rather than widget margins, which would fall
     outside the background and let the container show through. */
  gtk_widget_set_halign(mode_label, GTK_ALIGN_FILL);
  gtk_label_set_xalign(GTK_LABEL(mode_label), 0.0);
  /* A GtkLabel asks for the width of its whole text as its minimum, and the
     Scintilla view asks for 1x1, so without this the modeline would set the
     minimum width of the pane: splitting would either clip the pane or widen
     the frame. Ellipsizing drops that minimum to the ellipsis. */
  gtk_label_set_ellipsize(GTK_LABEL(mode_label), PANGO_ELLIPSIZE_END);
  gtk_box_pack_start(GTK_BOX(pane_box), mode_label, FALSE, FALSE, 0);

  /* Its own provider, so a pane's modeline can be recoloured on its own when
     the active pane changes. */
  mode_css = gtk_css_provider_new();
  gtk_style_context_add_provider(gtk_widget_get_style_context(mode_label),
    GTK_STYLE_PROVIDER(mode_css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

  mrb_iv_set(mrb, edit_win, mrb_intern_cstr(mrb, "@mode_label"),
    mrb_cptr_value(mrb, mode_label));
  mrb_iv_set(mrb, edit_win, mrb_intern_cstr(mrb, "@mode_css"),
    mrb_cptr_value(mrb, mode_css));
  mrb_iv_set(mrb, edit_win, mrb_intern_cstr(mrb, "@pane_box"),
    mrb_cptr_value(mrb, pane_box));

  return pane_box;
}

mrb_value
add_new_edit_win_with_tab(mrb_state *mrb, mrb_value frame, mrb_value buffer, GtkWidget *notebook)
{
  mrb_value edit_win;
  GtkWidget *pane_box, *layout_root;
  int i;

  /* edit window */
  /* initial buffer "*scratch*" */
  edit_win = mrb_funcall(mrb,
    mrb_obj_value(mrb_class_get_under(mrb, mrb_module_get(mrb, "Mrbmacs"), "EditWindowGtk")),
    "new", 6, frame, buffer, mrb_fixnum_value(0), mrb_fixnum_value(0),
    mrb_fixnum_value(80+6), mrb_fixnum_value(40));
  pane_box = build_pane_box(mrb, edit_win);

  /* The notebook page is a fixed container holding the layout root, so
     splitting and closing panes never touch the notebook itself. */
  layout_root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  layout_attach(layout_root, pane_box);
  mrb_iv_set(mrb, frame, mrb_intern_cstr(mrb, "@layout_native_handle"),
    mrb_cptr_value(mrb, layout_root));

  gtk_widget_show_all(layout_root);
  i = gtk_notebook_append_page(GTK_NOTEBOOK(notebook), layout_root, NULL);
  gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook), i);

  return edit_win;
}

/* Builds a pane for +buffer+ without attaching it to the layout. The caller
   inserts it with split_native_pane. */
static mrb_value
mrb_mrbmacs_frame_build_pane(mrb_state *mrb, mrb_value self)
{
  mrb_value buffer, edit_win;

  mrb_get_args(mrb, "o", &buffer);
  edit_win = mrb_funcall(mrb, self, "new_editwin", 5, buffer,
    mrb_fixnum_value(0), mrb_fixnum_value(0),
    mrb_fixnum_value(80+6), mrb_fixnum_value(40));
  build_pane_box(mrb, edit_win);

  return edit_win;
}

/* Replaces +pane+ in the layout with a GtkPaned holding +pane+ and +new_pane+,
   and returns the GtkPaned so the layout tree can keep the handle. */
static mrb_value
mrb_mrbmacs_frame_split_native_pane(mrb_state *mrb, mrb_value self)
{
  mrb_value pane, new_pane;
  mrb_bool horizontal;
  GtkWidget *box, *new_box, *parent, *paned;
  gboolean was_first = TRUE;
  gint extent;

  mrb_get_args(mrb, "oob", &pane, &new_pane, &horizontal);
  box = pane_box_of(mrb, pane);
  new_box = pane_box_of(mrb, new_pane);
  if (box == NULL || new_box == NULL) {
    return mrb_nil_value();
  }
  parent = gtk_widget_get_parent(box);
  if (parent == NULL) {
    return mrb_nil_value();
  }

  extent = horizontal ? gtk_widget_get_allocated_width(box)
                      : gtk_widget_get_allocated_height(box);
  paned = gtk_paned_new(horizontal ? GTK_ORIENTATION_HORIZONTAL
                                   : GTK_ORIENTATION_VERTICAL);

  if (GTK_IS_PANED(parent)) {
    was_first = (gtk_paned_get_child1(GTK_PANED(parent)) == box);
  }

  g_object_ref(box);
  gtk_container_remove(GTK_CONTAINER(parent), box);
  paned_attach(paned, box, TRUE);
  g_object_unref(box);
  paned_attach(paned, new_box, FALSE);

  if (GTK_IS_PANED(parent)) {
    paned_attach(parent, paned, was_first);
  } else {
    layout_attach(parent, paned);
  }
  gtk_paned_set_position(GTK_PANED(paned), extent / 2);
  gtk_widget_show_all(paned);

  return mrb_cptr_value(mrb, paned);
}

/* Drops +pane+ and lifts its sibling into the place their GtkPaned held. */
static mrb_value
mrb_mrbmacs_frame_remove_native_pane(mrb_state *mrb, mrb_value self)
{
  mrb_value pane;
  GtkWidget *box, *paned, *sibling, *grandparent;
  gboolean was_first = TRUE;

  mrb_get_args(mrb, "o", &pane);
  box = pane_box_of(mrb, pane);
  if (box == NULL) {
    return mrb_false_value();
  }
  paned = gtk_widget_get_parent(box);
  if (paned == NULL || !GTK_IS_PANED(paned)) {
    return mrb_false_value();
  }
  sibling = (gtk_paned_get_child1(GTK_PANED(paned)) == box)
    ? gtk_paned_get_child2(GTK_PANED(paned))
    : gtk_paned_get_child1(GTK_PANED(paned));
  grandparent = gtk_widget_get_parent(paned);
  if (sibling == NULL || grandparent == NULL) {
    return mrb_false_value();
  }
  if (GTK_IS_PANED(grandparent)) {
    was_first = (gtk_paned_get_child1(GTK_PANED(grandparent)) == paned);
  }

  g_object_ref(sibling);
  gtk_container_remove(GTK_CONTAINER(paned), sibling);
  /* Dropping the last reference destroys the pane and its Scintilla view. */
  gtk_container_remove(GTK_CONTAINER(paned), box);
  gtk_container_remove(GTK_CONTAINER(grandparent), paned);
  if (GTK_IS_PANED(grandparent)) {
    paned_attach(grandparent, sibling, was_first);
  } else {
    layout_attach(grandparent, sibling);
  }
  g_object_unref(sibling);
  gtk_widget_show_all(grandparent);

  return mrb_true_value();
}

/* Leaves +pane+ alone under the layout root and destroys every other pane. */
static mrb_value
mrb_mrbmacs_frame_keep_only_native_pane(mrb_state *mrb, mrb_value self)
{
  mrb_value pane, root_value;
  GtkWidget *box, *root, *parent;
  GList *children, *node;

  mrb_get_args(mrb, "o", &pane);
  box = pane_box_of(mrb, pane);
  root_value = mrb_iv_get(mrb, self, mrb_intern_cstr(mrb, "@layout_native_handle"));
  if (box == NULL || !mrb_cptr_p(root_value)) {
    return mrb_false_value();
  }
  root = (GtkWidget *)mrb_cptr(root_value);
  parent = gtk_widget_get_parent(box);
  if (parent == NULL) {
    return mrb_false_value();
  }

  g_object_ref(box);
  gtk_container_remove(GTK_CONTAINER(parent), box);
  children = gtk_container_get_children(GTK_CONTAINER(root));
  for (node = children; node != NULL; node = node->next) {
    gtk_container_remove(GTK_CONTAINER(root), GTK_WIDGET(node->data));
  }
  g_list_free(children);
  layout_attach(root, box);
  g_object_unref(box);
  gtk_widget_show_all(root);

  return mrb_true_value();
}

/* Moves the divider of the nearest enclosing GtkPaned of the given
   orientation, growing +pane+ by +delta+ pixels. */
static mrb_value
mrb_mrbmacs_frame_move_pane_divider(mrb_state *mrb, mrb_value self)
{
  mrb_value pane;
  mrb_int delta;
  mrb_bool horizontal;
  GtkWidget *node, *parent;
  GtkOrientation wanted;

  mrb_get_args(mrb, "oib", &pane, &delta, &horizontal);
  node = pane_box_of(mrb, pane);
  if (node == NULL) {
    return mrb_false_value();
  }
  wanted = horizontal ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL;

  for (parent = gtk_widget_get_parent(node); parent != NULL;
       node = parent, parent = gtk_widget_get_parent(node)) {
    if (GTK_IS_PANED(parent) &&
        gtk_orientable_get_orientation(GTK_ORIENTABLE(parent)) == wanted) {
      gint position = gtk_paned_get_position(GTK_PANED(parent));
      gboolean first = (gtk_paned_get_child1(GTK_PANED(parent)) == node);

      gtk_paned_set_position(GTK_PANED(parent),
        first ? position + (gint)delta : position - (gint)delta);
      return mrb_true_value();
    }
  }

  return mrb_false_value();
}

/* Allocated width or height of a pane, for the too-small-to-split check. */
static mrb_value
mrb_mrbmacs_frame_pane_extent(mrb_state *mrb, mrb_value self)
{
  mrb_value pane;
  mrb_bool horizontal;
  GtkWidget *box;

  mrb_get_args(mrb, "ob", &pane, &horizontal);
  box = pane_box_of(mrb, pane);
  if (box == NULL) {
    return mrb_fixnum_value(0);
  }

  return mrb_fixnum_value(horizontal ? gtk_widget_get_allocated_width(box)
                                     : gtk_widget_get_allocated_height(box));
}

static mrb_value
mrb_mrbmacs_frame_add_new_tab(mrb_state *mrb, mrb_value self)
{
  mrb_value buffer, edit_win, edit_win_list;
  struct mrb_mrbmacs_frame_data *fdata = (struct mrb_mrbmacs_frame_data *)DATA_PTR(self);

  mrb_get_args(mrb, "o", &buffer);
  /* edit window */
  /* initial buffer "*scratch*" */
  edit_win = add_new_edit_win_with_tab(mrb, self, buffer, fdata->notebook);
  mrb_iv_set(mrb, self, mrb_intern_cstr(mrb, "@view_win"), mrb_funcall(mrb, edit_win, "sci", 0));
  edit_win_list = mrb_iv_get(mrb, self, mrb_intern_cstr(mrb, "@edit_win_list"));
  mrb_funcall(mrb, edit_win_list, "push", 1, edit_win);
  mrb_iv_set(mrb, self, mrb_intern_cstr(mrb, "@edit_win"), edit_win);
  return mrb_nil_value();
}

static mrb_value
mrb_mrbmacs_frame_sync_tab(mrb_state *mrb, mrb_value self)
{
  int i;
  gint max_n;
  char *selected_buffer_name;
  const gchar *label_text;
  struct mrb_mrbmacs_frame_data *fdata = (struct mrb_mrbmacs_frame_data *)DATA_PTR(self);

  mrb_get_args(mrb, "z", &selected_buffer_name);
  label_text = gtk_notebook_get_tab_label_text(GTK_NOTEBOOK(fdata->notebook),
    gtk_notebook_get_nth_page(GTK_NOTEBOOK(fdata->notebook),
      gtk_notebook_get_current_page(GTK_NOTEBOOK(fdata->notebook))));
  if (strcmp(selected_buffer_name, label_text) == 0) {
    return mrb_nil_value();
  }
  max_n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(fdata->notebook));
  for (i = 0; i < max_n; i++) {
    label_text = gtk_notebook_get_tab_label_text(GTK_NOTEBOOK(fdata->notebook),
      gtk_notebook_get_nth_page(GTK_NOTEBOOK(fdata->notebook), i));
    if (label_text == NULL) {
      continue;
    }
    if (strcmp(selected_buffer_name, label_text) == 0) {
      gtk_notebook_set_current_page(GTK_NOTEBOOK(fdata->notebook), i);
      break;
    }
  }

  return mrb_nil_value();
}


static mrb_value
mrb_mrbmacs_frame_set_buffer_name(mrb_state *mrb, mrb_value self)
{
  struct mrb_mrbmacs_frame_data *fdata = (struct mrb_mrbmacs_frame_data *)DATA_PTR(self);
  char *buffer_name;

  mrb_get_args(mrb, "z", &buffer_name);
  gtk_notebook_set_tab_label_text(GTK_NOTEBOOK(fdata->notebook),
    gtk_notebook_get_nth_page(GTK_NOTEBOOK(fdata->notebook),
      gtk_notebook_get_current_page(GTK_NOTEBOOK(fdata->notebook))),
    buffer_name);
  return self;
}

/* A window is a notebook tab in this frontend, so the Ruby side needs to be
   able to select and close pages by index. @edit_win_list and the notebook
   pages are appended together, so the index is the same in both. */
static mrb_value
mrb_mrbmacs_frame_set_current_tab(mrb_state *mrb, mrb_value self)
{
  mrb_int index;
  struct mrb_mrbmacs_frame_data *fdata = (struct mrb_mrbmacs_frame_data *)DATA_PTR(self);

  mrb_get_args(mrb, "i", &index);
  if (index < 0 || index >= gtk_notebook_get_n_pages(GTK_NOTEBOOK(fdata->notebook))) {
    return mrb_false_value();
  }
  gtk_notebook_set_current_page(GTK_NOTEBOOK(fdata->notebook), (gint)index);
  return mrb_true_value();
}

/* Removing the page destroys the Scintilla widget it holds. The caller has to
   retain the document first if a buffer is still using it. */
static mrb_value
mrb_mrbmacs_frame_remove_tab(mrb_state *mrb, mrb_value self)
{
  mrb_int index;
  struct mrb_mrbmacs_frame_data *fdata = (struct mrb_mrbmacs_frame_data *)DATA_PTR(self);

  mrb_get_args(mrb, "i", &index);
  if (index < 0 || index >= gtk_notebook_get_n_pages(GTK_NOTEBOOK(fdata->notebook))) {
    return mrb_false_value();
  }
  gtk_notebook_remove_page(GTK_NOTEBOOK(fdata->notebook), (gint)index);
  return mrb_true_value();
}

void
mrb_mrbmacs_gtk_frame_tab_init(mrb_state *mrb)
{
  struct RClass *mrbmacs_module, *frame; 

  mrbmacs_module = mrb_module_get(mrb, "Mrbmacs");
  frame = mrb_class_get_under(mrb, mrbmacs_module, "Frame");

  mrb_define_method(mrb, frame, "add_new_tab",
    mrb_mrbmacs_frame_add_new_tab, MRB_ARGS_REQ(1));
  mrb_define_method(mrb, frame, "sync_tab",
    mrb_mrbmacs_frame_sync_tab, MRB_ARGS_REQ(1));
  mrb_define_method(mrb, frame, "set_buffer_name",
    mrb_mrbmacs_frame_set_buffer_name, MRB_ARGS_REQ(1));
  mrb_define_method(mrb, frame, "set_current_tab",
    mrb_mrbmacs_frame_set_current_tab, MRB_ARGS_REQ(1));
  mrb_define_method(mrb, frame, "remove_tab",
    mrb_mrbmacs_frame_remove_tab, MRB_ARGS_REQ(1));
  mrb_define_method(mrb, frame, "build_pane",
    mrb_mrbmacs_frame_build_pane, MRB_ARGS_REQ(1));
  mrb_define_method(mrb, frame, "split_native_pane",
    mrb_mrbmacs_frame_split_native_pane, MRB_ARGS_REQ(3));
  mrb_define_method(mrb, frame, "remove_native_pane",
    mrb_mrbmacs_frame_remove_native_pane, MRB_ARGS_REQ(1));
  mrb_define_method(mrb, frame, "keep_only_native_pane",
    mrb_mrbmacs_frame_keep_only_native_pane, MRB_ARGS_REQ(1));
  mrb_define_method(mrb, frame, "pane_extent",
    mrb_mrbmacs_frame_pane_extent, MRB_ARGS_REQ(2));
  mrb_define_method(mrb, frame, "move_pane_divider",
    mrb_mrbmacs_frame_move_pane_divider, MRB_ARGS_REQ(3));

}
