package com.websitedevelopmentstudios.mobileps3;

import android.app.Activity;
import android.os.Bundle;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.nio.charset.StandardCharsets;
import java.util.Locale;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;

public final class MainActivity extends Activity {
    private EditText hostInput;
    private TextView message;
    private String host = "";
    private static final int PORT = 9021;
    private ScheduledExecutorService sender;
    private ControllerSurface surface;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().requestFeature(Window.FEATURE_NO_TITLE);
        getWindow().setFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN, WindowManager.LayoutParams.FLAG_FULLSCREEN);
        showPairing();
    }

    private void showPairing() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER);
        root.setPadding(32, 24, 32, 24);
        root.setBackgroundColor(Color.rgb(18, 19, 22));

        TextView title = new TextView(this);
        title.setText("MOBILE TO PS3");
        title.setTextColor(Color.WHITE);
        title.setTextSize(26);
        title.setGravity(Gravity.CENTER);
        root.addView(title);

        TextView subtitle = new TextView(this);
        subtitle.setText("Connect your phone and PS3 to the same Wi-Fi network.");
        subtitle.setTextColor(Color.LTGRAY);
        subtitle.setGravity(Gravity.CENTER);
        subtitle.setPadding(0, 12, 0, 20);
        root.addView(subtitle);

        hostInput = new EditText(this);
        hostInput.setSingleLine(true);
        hostInput.setHint("PS3 IP address");
        hostInput.setTextColor(Color.WHITE);
        hostInput.setHintTextColor(Color.GRAY);
        hostInput.setTextSize(18);
        root.addView(hostInput, new LinearLayout.LayoutParams(320, 58));

        Button connect = new Button(this);
        connect.setText("CONNECT");
        root.addView(connect);
        message = new TextView(this);
        message.setTextColor(Color.LTGRAY);
        message.setGravity(Gravity.CENTER);
        message.setPadding(0, 14, 0, 0);
        root.addView(message);
        connect.setOnClickListener(v -> {
            String value = hostInput.getText().toString().trim();
            if (value.isEmpty()) { message.setText("Enter the PS3 IP address."); return; }
            host = value;
            surface = new ControllerSurface();
            setContentView(surface);
            startSending();
        });
        setContentView(root);
    }

    private void startSending() {
        if (sender != null) sender.shutdownNow();
        sender = Executors.newSingleThreadScheduledExecutor();
        sender.scheduleAtFixedRate(() -> {
            ControllerSurface current = surface;
            if (current == null || host.isEmpty()) return;
            byte[] bytes = current.packet().getBytes(StandardCharsets.UTF_8);
            try (DatagramSocket socket = new DatagramSocket()) {
                socket.send(new DatagramPacket(bytes, bytes.length, InetAddress.getByName(host), PORT));
            } catch (Exception ignored) { }
        }, 0, 33, TimeUnit.MILLISECONDS);
    }

    @Override protected void onDestroy() {
        if (sender != null) sender.shutdownNow();
        super.onDestroy();
    }

    private final class ControllerSurface extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final float[] axes = new float[4];
        private final int[] stickPointer = {-1, -1};
        private final float[] stickCenterX = new float[2], stickCenterY = new float[2];
        private float stickRadius;
        private int buttons;
        private final float[] pointerX = new float[16], pointerY = new float[16];
        private final boolean[] pointerActive = new boolean[16];

        ControllerSurface() { super(MainActivity.this); setLayerType(View.LAYER_TYPE_HARDWARE, null); }

        private float clamp(float n) { return Math.max(-1f, Math.min(1f, n)); }
        private void updateStick(int stick, float x, float y) {
            float dx = (x - stickCenterX[stick]) / stickRadius;
            float dy = (y - stickCenterY[stick]) / stickRadius;
            float magnitude = (float)Math.sqrt(dx * dx + dy * dy);
            if (magnitude > 1f) { dx /= magnitude; dy /= magnitude; }
            axes[stick * 2] = clamp(dx);
            axes[stick * 2 + 1] = clamp(dy);
        }
        private void releaseStick(int stick) {
            stickPointer[stick] = -1;
            axes[stick * 2] = axes[stick * 2 + 1] = 0f;
        }
        String packet() {
            return String.format(Locale.US,
                "{\"v\":1,\"lx\":%.3f,\"ly\":%.3f,\"rx\":%.3f,\"ry\":%.3f,\"buttons\":%d}",
                axes[0], axes[1], axes[2], axes[3], buttons);
        }

        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight();
            stickCenterX[0] = w * .19f; stickCenterY[0] = h * .73f;
            stickCenterX[1] = w * .81f; stickCenterY[1] = h * .73f;
            stickRadius = Math.min(h * .18f, w * .095f);
            c.drawColor(Color.rgb(18,19,22));
            paint.setColor(Color.rgb(31,33,38));
            c.drawRoundRect(new RectF(12,12,w-12,h-12),28,28,paint);
            paint.setColor(Color.rgb(47,49,55));
            c.drawRoundRect(new RectF(24,22,w-24,h*.19f),20,20,paint);
            paint.setTextAlign(Paint.Align.CENTER);
            paint.setColor(Color.WHITE); paint.setTextSize(20);
            c.drawText("MOBILE TO PS3",w/2,h*.105f,paint);
            paint.setColor(Color.LTGRAY); paint.setTextSize(11);
            c.drawText("CONNECTED CONTROLLER  •  WI-FI",w/2,h*.155f,paint);

            drawPill(c,w*.12f,h*.28f,"L1 / L2");
            drawPill(c,w*.88f,h*.28f,"R1 / R2");
            drawKey(c,w*.43f,h*.105f,"SELECT",19);
            drawKey(c,w*.57f,h*.105f,"START",19);
            float keyRadius = Math.max(22f, Math.min(h*.035f, w*.025f));
            drawKey(c,w*.19f,h*.39f,"▲",keyRadius); drawKey(c,w*.19f,h*.54f,"▼",keyRadius);
            drawKey(c,w*.12f,h*.465f,"◀",keyRadius); drawKey(c,w*.26f,h*.465f,"▶",keyRadius);
            drawKey(c,w*.81f,h*.39f,"△",keyRadius); drawKey(c,w*.88f,h*.51f,"○",keyRadius);
            drawKey(c,w*.74f,h*.51f,"□",keyRadius); drawKey(c,w*.81f,h*.63f,"×",keyRadius);
            drawStick(c,0,"MOVE"); drawStick(c,1,"LOOK");
        }

        private void drawKey(Canvas c,float x,float y,String label,float radius) {
            paint.setColor(Color.rgb(59,62,69)); c.drawCircle(x,y,radius,paint);
            paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(2);
            paint.setColor(Color.rgb(104,109,119)); c.drawCircle(x,y,radius,paint);
            paint.setStyle(Paint.Style.FILL); paint.setColor(Color.WHITE);
            paint.setTextAlign(Paint.Align.CENTER); paint.setTextSize(label.length()>2?9:18);
            c.drawText(label,x,y+6,paint);
        }
        private void drawPill(Canvas c,float x,float y,String label) {
            paint.setColor(Color.rgb(59,62,69));
            c.drawRoundRect(new RectF(x-53,y-18,x+53,y+18),12,12,paint);
            paint.setColor(Color.WHITE); paint.setTextSize(Math.max(12f,getHeight()*.016f)); paint.setTextAlign(Paint.Align.CENTER);
            c.drawText(label,x,y+4,paint);
        }
        private void drawStick(Canvas c,int index,String label) {
            float x=stickCenterX[index], y=stickCenterY[index], dx=axes[index*2], dy=axes[index*2+1];
            paint.setColor(Color.rgb(47,50,57)); c.drawCircle(x,y,stickRadius,paint);
            paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(2); paint.setColor(Color.rgb(102,107,117));
            c.drawCircle(x,y,stickRadius,paint); paint.setStyle(Paint.Style.FILL);
            paint.setColor(Color.rgb(90,95,105)); c.drawCircle(x+dx*stickRadius,y+dy*stickRadius,stickRadius*.39f,paint);
            paint.setColor(Color.rgb(222,224,228)); c.drawCircle(x+dx*stickRadius,y+dy*stickRadius,stickRadius*.20f,paint);
            paint.setColor(Color.LTGRAY); paint.setTextSize(11); paint.setTextAlign(Paint.Align.CENTER);
            c.drawText(label,x,y+stickRadius+18,paint);
        }

        private boolean near(float x,float y,float cx,float cy,float r) {
            float dx=x-cx, dy=y-cy;
            return dx*dx+dy*dy <= r*r;
        }
        private int hitButton(float x,float y) {
            float w=getWidth(), h=getHeight(), r=Math.max(28f,Math.min(h*.055f,w*.03f));
            // Bits match the PS3 LDD bridge's DS45_B_* input flags.
            if (near(x,y,w*.19f,h*.39f,r)) return 0x00008000; // D-pad up
            if (near(x,y,w*.19f,h*.54f,r)) return 0x00020000; // D-pad down
            if (near(x,y,w*.12f,h*.465f,r)) return 0x00040000; // D-pad left
            if (near(x,y,w*.26f,h*.465f,r)) return 0x00010000; // D-pad right
            if (near(x,y,w*.81f,h*.39f,r)) return 0x00000008; // Triangle
            if (near(x,y,w*.88f,h*.51f,r)) return 0x00000002; // Circle
            if (near(x,y,w*.74f,h*.51f,r)) return 0x00000004; // Square
            if (near(x,y,w*.81f,h*.63f,r)) return 0x00000001; // Cross
            if (y > h*.245f && y < h*.315f && x > w*.065f && x < w*.175f)
                return x < w*.12f ? 0x00000040 : 0x00000010; // L2 / L1
            if (y > h*.245f && y < h*.315f && x > w*.825f && x < w*.935f)
                return x < w*.88f ? 0x00000080 : 0x00000020; // R2 / R1
            if (y < h*.145f && x > w*.39f && x < w*.48f) return 0x00000100; // Select
            if (y < h*.145f && x > w*.52f && x < w*.61f) return 0x00000200; // Start
            return 0;
        }
        private void recomputeButtons() {
            int mask=0;
            for(int i=0;i<pointerActive.length;i++) if(pointerActive[i]) mask |= hitButton(pointerX[i],pointerY[i]);
            buttons=mask;
        }
        private void updatePointer(MotionEvent e,int i) {
            int id=e.getPointerId(i);
            if(id>=pointerActive.length) return;
            pointerX[id]=e.getX(i); pointerY[id]=e.getY(i); pointerActive[id]=true;
            for(int s=0;s<2;s++) if(stickPointer[s]==id) updateStick(s,pointerX[id],pointerY[id]);
        }
        private void endPointer(int id) {
            if(id>=pointerActive.length) return;
            pointerActive[id]=false;
            for(int s=0;s<2;s++) if(stickPointer[s]==id) releaseStick(s);
        }
        @Override public boolean onTouchEvent(MotionEvent e) {
            int action=e.getActionMasked(), index=e.getActionIndex();
            if(action==MotionEvent.ACTION_DOWN || action==MotionEvent.ACTION_POINTER_DOWN) {
                int id=e.getPointerId(index);
                if(id<pointerActive.length) {
                    float x=e.getX(index), y=e.getY(index), w=getWidth(), h=getHeight();
                    pointerX[id]=x; pointerY[id]=y; pointerActive[id]=true;
                    if(y>h*.55f && x<w*.43f && stickPointer[0]<0) {
                        stickPointer[0]=id; updateStick(0,x,y);
                    } else if(y>h*.55f && x>w*.57f && stickPointer[1]<0) {
                        stickPointer[1]=id; updateStick(1,x,y);
                    }
                }
            } else if(action==MotionEvent.ACTION_MOVE) {
                for(int i=0;i<e.getPointerCount();i++) updatePointer(e,i);
            } else if(action==MotionEvent.ACTION_UP || action==MotionEvent.ACTION_POINTER_UP || action==MotionEvent.ACTION_CANCEL) {
                if(action==MotionEvent.ACTION_CANCEL) {
                    for(int i=0;i<pointerActive.length;i++) endPointer(i);
                } else endPointer(e.getPointerId(index));
            }
            recomputeButtons(); invalidate(); return true;
        }
    }
}
