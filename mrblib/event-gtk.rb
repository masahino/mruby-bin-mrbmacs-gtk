module Mrbmacs
  class ApplicationGtk
    def add_io_read_event(io, &proc)
      @readings.push io
      @io_handler[io] = proc
      @gtk_io_sources ||= {}
      @gtk_io_sources[io] = add_gtk_io_callback(io)
    end

    def del_io_read_event(io)
      @readings.delete io
      @io_handler.delete(io)
      source_id = @gtk_io_sources.delete(io) unless @gtk_io_sources.nil?
      del_gtk_io_callback(source_id) unless source_id.nil?
      io.close unless io.closed?
    end

    def init_gtk_sci_event
      add_sci_event(Scintilla::SCN_URIDROPPED) do |_app, scn|
        filename = scn['text'].gsub('file://', '').chomp
        find_file(filename)
      end
    end
  end
end
