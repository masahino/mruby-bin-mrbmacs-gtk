module Mrbmacs
  # ApplicationGtk
  class ApplicationGtk < ApplicationGui
    # A buffer does not get a window of its own. As in the other frontends it
    # is shown by swapping the document of the current window.
    def add_buffer_to_frame(buffer)
    end

    # GTK splits with a tree of GtkPaned, not with the terminal cell rectangle
    # the base version divides. The new pane shows the current buffer and
    # point stays where it was, as it does in the other frontends.
    def split_window(horizontal)
      active_pane = @frame.edit_win
      unless @frame.pane_can_split?(
        active_pane, horizontal, minimum_split_extent(active_pane, horizontal)
      )
        @frame.echo_puts('too small for splitting')
        return
      end

      new_pane = @frame.build_pane(@current_buffer)
      new_pane.init_buffer(@current_buffer)
      apply_keymap(new_pane.sci, @keymap) unless @keymap.nil?
      unless @theme.nil?
        new_pane.apply_theme(@theme)
        apply_theme_to_mode(@current_buffer.mode, new_pane, @theme)
      end

      split = @frame.active_tab.split(
        active_pane, new_pane, horizontal ? :horizontal : :vertical
      )
      split.native_handle = @frame.split_native_pane(active_pane, new_pane, horizontal)
      @frame.sync_edit_win_list
      @frame.modeline(self, active_pane)
      @frame.modeline(self, new_pane)
      @frame.switch_window(active_pane)
    end

    # Ten columns across, or three lines plus the modeline, is the smallest
    # half worth having.
    def minimum_split_extent(pane, horizontal)
      if horizontal
        pane.sci.sci_text_width(Scintilla::STYLE_DEFAULT, '0' * 10)
      else
        pane.sci.sci_text_height(0) * 3 + 22
      end
    end

    def sci_notify(notify)
      $stderr.puts notify['code'] if $DEBUG
      call_sci_event(notify)
    end

    # Determines the modifier based on the state.
    def get_modifier_string(state)
      return 'C-' if (state & (1 << 2)) != 0
      return 'M-' if (state & (1 << 28)) != 0
      ''
    end

    # Determines the input string based on the key value.
    def get_input_string(keyval)
      case keyval
      when 0xff09 then 'Tab'
      when 0xff0d then 'Enter'
      when 0..255 then keyval.chr
      else ''
      end
    end

    def key_press(state, keyval)
      #      @frame.view_win.sci_set_empty_selection(@frame.view_win.sci_get_current_pos())
      send_key = true
      key_str = ''
      mod_str = get_modifier_string(state)
      input_str = get_input_string(keyval)

      return true if @frame.view_win.sci_get_focus == false && %w[Tab Enter].include?(input_str)

      if input_str != ''
        key_str = "#{@prefix_key}#{mod_str}#{input_str}"

        add_recent_key(mod_str + input_str)
        command = key_scan(key_str)
        if !command.nil?
          if command.is_a?(Integer)
            #            @frame.view_win.send_message(command, nil, nil)
            @prefix_key = ''
          end
          if command == 'prefix'
            @prefix_key = "#{key_str} "
          else
            extend(command)
            @prefix_key = ''
          end
          send_key = false
        else
          @prefix_key = ''
        end
      elsif keyval == 0xff1b # GDK_KEY_Escape
        @prefix_key = 'M-'
        send_key = false
      end
      $stderr.puts key_str if $DEBUG
      @frame.modeline(self)
      send_key
    end

    def select_font
      font = @frame.select_font
      if font != nil
        @frame.set_font(font[0], font[1])
        @current_buffer.mode.apply_theme(@frame.view_win, @theme)
      end
    end
  end
end
