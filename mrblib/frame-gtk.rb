module Mrbmacs
  class Frame
    # Initial editor grid, shared with the Cocoa frontend so the two GUI
    # frontends open at the same size (landscape, ~1.4:1).
    INITIAL_COLUMNS = 120
    INITIAL_LINES = 40

    attr_accessor :mainwin

    attr_reader :tabs
    attr_accessor :active_tab

    def initialize(buffer)
      frame_gtk_init(buffer, INITIAL_COLUMNS, INITIAL_LINES)
      #      set_style_gtk
      #      @edit_win.set_sci_default
      #      @edit_win.set_margin
      @sci_notifications = [] # for compatible
      # frame_gtk_init built the first pane and left it in @edit_win.
      @active_tab = TabLayout.new(@edit_win)
      @tabs = [@active_tab]
      sync_edit_win_list
      setup_echo_win
    end

    # FrameBase repaints every window but knows nothing about which pane is
    # active, so the modeline colours are applied here.
    def apply_theme(theme)
      super
      edit_win_list.each { |pane| pane.apply_modeline_theme(pane.equal?(active_pane)) }
    end

    def new_editwin(buffer, left, top, width, height)
      EditWindowGtk.new(self, buffer, left, top, width, height)
    end

    # --- one tab, one layout of panes ------------------------------------
    # A notebook page is a pane: the Scintilla view with its own modeline
    # underneath. The layout tree lives in @active_tab, and the FrameBase
    # accessors below are derived from it rather than stored, so a pane can
    # never be left behind in a stale @edit_win. The native side is a tree of
    # GtkPaned under the notebook page, built by the primitives in
    # mrbmacs-tab.c.

    def active_pane
      @active_tab.active_pane
    end

    def edit_win
      active_pane
    end

    def view_win
      active_pane.sci
    end

    def edit_win_list
      @active_tab.panes
    end

    # Overrides the C definition, which selected a page by its label. base
    # calls this when the current window changed buffer, so the label of the
    # page showing that window is what has to follow.
    def sync_tab(buffer_name)
      set_buffer_name(buffer_name)
    end

    # The base version is not usable here: it goes through focus_in /
    # focus_out, which reach Scintilla#refresh, a curses and termbox only
    # method.
    def switch_window(new_pane)
      return unless edit_win_list.include?(new_pane)

      old_pane = active_pane
      @active_tab.active_pane = new_pane
      old_pane.apply_modeline_theme(false) unless old_pane.equal?(new_pane)
      new_pane.apply_modeline_theme(true)
      new_pane.sci.sci_grab_focus
    end

    def delete_window(target_pane)
      if edit_win_list.size == 1
        echo_puts('Atempt to delete sole ordinary window')
        return
      end

      retain_document(target_pane)
      survivor = @active_tab.delete(target_pane)
      remove_native_pane(target_pane)
      sync_edit_win_list
      switch_window(survivor)
    end

    def delete_other_window
      removed = edit_win_list.reject { |pane| pane.equal?(active_pane) }
      removed.each { |pane| retain_document(pane) }
      @active_tab.keep_only(active_pane)
      keep_only_native_pane(active_pane)
      removed.each { |pane| pane.parent = nil }
      sync_edit_win_list
      switch_window(active_pane)
    end

    def enlarge_window(pane, lines)
      move_pane_divider(pane, pane.sci.sci_text_height(0) * lines, false)
    end

    def enlarge_window_horizontally(pane, columns)
      move_pane_divider(
        pane, pane.sci.sci_text_width(Scintilla::STYLE_DEFAULT, '0') * columns, true
      )
    end

    # A pane needs room for both halves before it can split.
    def pane_can_split?(pane, horizontal, minimum_extent)
      extent = pane_extent(pane, horizontal)
      # A pane GTK has not allocated yet reports 1. A -l script runs before the
      # main loop, so nothing is known about the size at that point; refusing
      # there would make splitting untestable.
      return true if extent <= 1

      extent >= minimum_extent * 2
    end

    # Closing a pane destroys its Scintilla view, which holds the reference the
    # buffer's document lives on. Claim one first.
    def retain_document(pane)
      buffer = pane.buffer
      return if buffer.nil? || buffer.docpointer.nil?

      pane.sci.sci_add_refdocument(buffer.docpointer)
    end
    private :retain_document

    # FrameBase reaches @edit_win_list directly in apply_theme and
    # refresh_all, so the ivar has to follow the layout tree.
    def sync_edit_win_list
      @edit_win_list = @active_tab.panes
    end

    def set_style_gtk
      view_win.sci_marker_define(Scintilla::SC_MARKNUM_FOLDEROPEN, Scintilla::SC_MARK_BOXMINUS)
      view_win.sci_marker_set_fore(Scintilla::SC_MARKNUM_FOLDEROPEN, 0xffffff)
      view_win.sci_marker_set_back(Scintilla::SC_MARKNUM_FOLDEROPEN, 0x000000)
      view_win.sci_marker_define(Scintilla::SC_MARKNUM_FOLDER, Scintilla::SC_MARK_BOXPLUS)
      view_win.sci_marker_set_fore(Scintilla::SC_MARKNUM_FOLDER, 0xffffff)
      view_win.sci_marker_set_back(Scintilla::SC_MARKNUM_FOLDER, 0x000000)
      view_win.sci_marker_define(Scintilla::SC_MARKNUM_FOLDERSUB, Scintilla::SC_MARK_VLINE)
      view_win.sci_marker_set_fore(Scintilla::SC_MARKNUM_FOLDERSUB, 0xffffff)
      view_win.sci_marker_set_back(Scintilla::SC_MARKNUM_FOLDERSUB, 0x000000)
      view_win.sci_marker_define(Scintilla::SC_MARKNUM_FOLDERTAIL, Scintilla::SC_MARK_LCORNER)
      view_win.sci_marker_set_fore(Scintilla::SC_MARKNUM_FOLDERTAIL, 0xffffff)
      view_win.sci_marker_set_back(Scintilla::SC_MARKNUM_FOLDERTAIL, 0x000000)
      view_win.sci_marker_define(Scintilla::SC_MARKNUM_FOLDEREND, Scintilla::SC_MARK_BOXPLUSCONNECTED)
      view_win.sci_marker_set_fore(Scintilla::SC_MARKNUM_FOLDEREND, 0xffffff)
      view_win.sci_marker_set_back(Scintilla::SC_MARKNUM_FOLDEREND, 0x000000)
      view_win.sci_marker_define(Scintilla::SC_MARKNUM_FOLDEROPENMID, Scintilla::SC_MARK_BOXMINUSCONNECTED)
      view_win.sci_marker_set_fore(Scintilla::SC_MARKNUM_FOLDEROPENMID, 0xffffff)
      view_win.sci_marker_set_back(Scintilla::SC_MARKNUM_FOLDEROPENMID, 0x000000)
      view_win.sci_marker_define(Scintilla::SC_MARKNUM_FOLDERMIDTAIL, Scintilla::SC_MARK_TCORNER)
      view_win.sci_marker_set_fore(Scintilla::SC_MARKNUM_FOLDERMIDTAIL, 0xffffff)
      view_win.sci_marker_set_back(Scintilla::SC_MARKNUM_FOLDERMIDTAIL, 0x000000)
    end

    def echo_puts(text)
      return if @echo_win.nil?

      msg = text.to_s
      @echo_win.sci_clear_all
      @echo_win.sci_add_text(msg.bytesize, msg)
      @echo_win.sci_document_end
    end

    # --- non-modal echo prompts (isearch / query-replace) ---------------
    # The pattern is edited directly in @echo_win while the frame is in
    # echo_key_mode; control keys go through ApplicationGtk#echo_key.

    def start_isearch(prompt)
      @echo_win.sci_clear_all
      echo_set_prompt(prompt)
      @echo_win.sci_grab_focus
      echo_key_mode(true)
    end

    def update_isearch_prompt(prompt)
      echo_set_prompt(prompt)
    end

    def set_isearch_text(text)
      @echo_win.sci_clear_all
      @echo_win.sci_add_text(text.bytesize, text)
      @echo_win.sci_document_end
    end

    def finish_isearch
      echo_key_mode(false)
      @echo_win.sci_clear_all
      echo_set_prompt('')
      @echo_win.sci_add_text(1, ' ')
      @echo_win.sci_clear_all
      view_win.sci_grab_focus
    end

    def start_query_replace(prompt)
      @echo_win.sci_clear_all
      echo_set_prompt(prompt)
      @echo_win.sci_grab_focus
      echo_key_mode(true)
    end

    def finish_query_replace
      echo_key_mode(false)
      @echo_win.sci_clear_all
      echo_set_prompt('')
      @echo_win.sci_add_text(1, ' ')
      @echo_win.sci_clear_all
      view_win.sci_grab_focus
    end

    def echo_gets(prompt, text = '', &block)
      @echo_win.sci_clear_all
      echo_set_prompt(prompt)
      @echo_win.sci_add_text(text.bytesize, text)
      input = nil

      loop do
        case wait_echo_event
        when :cancel
          break
        when :enter
          if @echo_win.sci_autoc_active
            @echo_win.sci_autoc_complete
          else
            input = @echo_win.sci_get_line(0)
            break
          end
        when :tab
          complete_echo_input(block) unless block.nil?
        end
      end
      input
    ensure
      @echo_win.sci_autoc_cancel unless @echo_win.nil?
      echo_set_prompt('') unless @echo_win.nil?
      @echo_win.sci_add_text(1, ' ') unless @echo_win.nil?
      @echo_win.sci_clear_all unless @echo_win.nil?
      view_win.sci_grab_focus
    end

    def complete_echo_input(block)
      input_text = @echo_win.sci_get_line(0)
      was_active = @echo_win.sci_autoc_active
      @echo_win.sci_autoc_cancel if was_active
      completion_list, length = block.call(input_text)

      if was_active
        candidates = completion_list.split(@echo_win.sci_autoc_get_separator.chr)
        common = Mrbmacs.common_prefix(candidates)
        unless common.nil?
          suffix = common[length..]
          @echo_win.sci_add_text(suffix.bytesize, suffix) unless suffix.nil?
          length = common.length
        end
      end
      @echo_win.sci_autoc_show(length, completion_list)
    end

    def y_or_n(prompt)
      read_choice(prompt, { 'y' => true, 'n' => false }) == true
    end

    def read_choice(prompt, choices)
      @echo_win.sci_clear_all
      echo_set_prompt(prompt)
      loop do
        key = wait_choice_event
        return :cancel if key.nil?

        choice = choices[key.downcase]
        return choice unless choice.nil?
      end
    ensure
      @echo_win.sci_clear_all unless @echo_win.nil?
      echo_set_prompt('') unless @echo_win.nil?
      view_win.sci_grab_focus
    end

    def send_key(key, win = nil)
    end

    # Every pane carries its own modeline, as in the terminal and Cocoa
    # frontends. The label belongs to the notebook page, so the window decides
    # where the text goes.
    def modeline(app, win = edit_win)
      win.set_mode_text(get_mode_str(app))
      win.apply_modeline_theme(win.equal?(active_pane))
    end

    def modeline_refresh(app)
      modeline(app)
    end

    def read_buffername(prompt)
      echo_gets(prompt)
    end

    def waitkey(_win)
      if @key_buffer.size > 0
        @key_buffer.pop
      else
        false
      end
    end

    def set_font(font, size)
      edit_win_list.each do |w|
        w.set_font(font, size)
        w.set_style_gtk
        w.apply_theme(@theme)
      end
    end

    def exit
    end
  end
end
