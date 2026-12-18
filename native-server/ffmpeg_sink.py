"""POSIX native media output; bounded queues, independent audio/video pipes."""
import os, queue, shutil, subprocess, threading
from pathlib import Path
class Sink:
    def __init__(self,width,height,destination,kind='record',encoder='libx264'):
        if os.name!='posix':raise ValueError('Native FFmpeg pipe output currently requires POSIX')
        if not shutil.which('ffmpeg'):raise ValueError('FFmpeg unavailable')
        if encoder not in ('libx264','h264_nvenc','h264_qsv','h264_vaapi','h264_videotoolbox','h264_amf'):raise ValueError('Unsupported encoder')
        if kind=='rtmp' and not destination.startswith(('rtmp://','rtmps://')):raise ValueError('RTMP(S) destination required')
        if kind not in ('record','rtmp','decklink','ndi'):raise ValueError('Unsupported output')
        self.queues=[queue.Queue(12),queue.Queue(12)];self.failed=False;self.threads=[]
        vr,vw=os.pipe();ar,aw=os.pipe()
        cmd=['ffmpeg','-hide_banner','-loglevel','error','-nostdin']
        if encoder=='h264_vaapi':cmd+=['-vaapi_device',os.environ.get('STUDIO_VAAPI_DEVICE','/dev/dri/renderD128')]
        cmd+=['-thread_queue_size','32','-f','rawvideo','-pix_fmt','rgb24','-video_size',f'{width}x{height}','-framerate','30','-i',f'pipe:{vr}','-thread_queue_size','32','-f','s16le','-ar','48000','-ac','2','-i',f'pipe:{ar}']
        if kind in ('record','rtmp'):
            fmt=['-vf','format=nv12,hwupload'] if encoder=='h264_vaapi' else ['-pix_fmt','yuv420p']
            cmd+=fmt+['-c:v',encoder,'-b:v','4M','-g','60','-c:a','aac','-b:a','160k','-f','matroska' if kind=='record' else 'flv',destination]
        elif kind=='decklink':cmd+=['-vf','scale=1920:1080,fps=30,format=uyvy422','-c:a','pcm_s16le','-f','decklink',destination]
        else:cmd+=['-vf','format=uyvy422','-f','libndi_newtek',destination]
        try:self.process=subprocess.Popen(cmd,pass_fds=(vr,ar),stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        except Exception:
            os.close(vw);os.close(aw);raise
        finally:os.close(vr);os.close(ar)
        for fd,q in zip((vw,aw),self.queues):
            t=threading.Thread(target=self._writer,args=(fd,q),daemon=True);t.start();self.threads.append(t)
    def _writer(self,fd,q):
        try:
            with os.fdopen(fd,'wb',buffering=0) as stream:
                while True:
                    data=q.get()
                    if data is None:break
                    view=memoryview(data)
                    while view:
                        written=stream.write(view)
                        if not written:raise BrokenPipeError
                        view=view[written:]
        except (BrokenPipeError,OSError):self.failed=True
    def push(self,video,audio):
        if self.failed or self.process.poll() is not None:raise ValueError('Output stopped')
        if any(q.full() for q in self.queues):self.failed=True;raise ValueError('Output backpressure')
        self.queues[0].put_nowait(video);self.queues[1].put_nowait(audio)
    def close(self):
        for q in self.queues:
            try:q.put(None,timeout=1)
            except queue.Full:self.failed=True
        try:self.process.wait(timeout=8)
        except subprocess.TimeoutExpired:self.process.kill();self.process.wait()
        for t in self.threads:t.join(timeout=1)
        if self.process.returncode:self.failed=True
