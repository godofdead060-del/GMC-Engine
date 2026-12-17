package com.gmc.engine;

import android.app.Activity;
import android.app.AlertDialog;
import android.net.Uri;
import android.opengl.GLSurfaceView;
import android.opengl.GLES20;
import android.opengl.Matrix;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.widget.*;
import org.json.JSONArray;
import org.json.JSONObject;
import java.io.*;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.FloatBuffer;
import java.util.ArrayList;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

public class EditorActivity extends Activity {
    private final ArrayList<String> objects = new ArrayList<>();
    private LinearLayout hierarchy, inspector, console;
    private TextView selectionLabel, status;
    private SceneView scene;
    private Uri projectUri;
    private String projectName = "Untitled";
    private int selected = -1;
    private int objectCount = 0;

    private int dp(float v){return (int)(v*getResources().getDisplayMetrics().density+.5f);}
    private TextView label(String s,int size,int color){TextView t=new TextView(this);t.setText(s);t.setTextSize(size);t.setTextColor(color);return t;}
    private LinearLayout panel(String title){
        LinearLayout p=new LinearLayout(this);p.setOrientation(1);p.setPadding(dp(8),dp(6),dp(8),dp(6));p.setBackgroundColor(0xff182437);
        TextView h=label(title,13,0xffdce7f7);h.setTypeface(null,1);p.addView(h);return p;
    }
    private Button action(String s,Runnable r){Button b=new Button(this);b.setText(s);b.setTextSize(11);b.setAllCaps(false);b.setTextColor(-1);b.setPadding(dp(5),0,dp(5),0);b.setOnClickListener(v->r.run());return b;}
    @Override public void onCreate(Bundle b){super.onCreate(b);getWindow().setStatusBarColor(0xff101827);getWindow().setNavigationBarColor(0xff101827);
        Uri u=getIntent().getData();if(u!=null)projectUri=u;projectName=getIntent().getStringExtra("gmc.project.name");if(projectName==null)projectName="GMC Project";
        objects.add("Main Camera");objects.add("Directional Light");selected=0;buildEditor();}
    private void buildEditor(){
        LinearLayout root=new LinearLayout(this);root.setOrientation(1);root.setBackgroundColor(0xff101827);setContentView(root);
        LinearLayout menu=new LinearLayout(this);menu.setGravity(Gravity.CENTER_VERTICAL);menu.setBackgroundColor(0xff131e2e);root.addView(menu,new LinearLayout.LayoutParams(-1,dp(42)));
        TextView brand=label("  GMC  |  "+projectName,14,0xffffffff);brand.setTypeface(null,1);menu.addView(brand,new LinearLayout.LayoutParams(0,-1,1));
        menu.addView(action("File",()->fileMenu()));menu.addView(action("Edit",()->toast("Undo / Redo")));menu.addView(action("Assets",()->toast("Asset browser")));menu.addView(action("Help",()->toast("GMC Engine editor")));
        LinearLayout tools=new LinearLayout(this);tools.setGravity(Gravity.CENTER_VERTICAL);tools.setPadding(dp(5),0,dp(5),0);tools.setBackgroundColor(0xff1c2b40);root.addView(tools,new LinearLayout.LayoutParams(-1,dp(46)));
        tools.addView(action("＋ Object",()->addObject()));tools.addView(action("Move",()->toast("Move tool selected")));tools.addView(action("Rotate",()->toast("Rotate tool selected")));tools.addView(action("Scale",()->toast("Scale tool selected")));
        tools.addView(action("▶ Play",()->toast("Play mode is not implemented yet")));tools.addView(action("Ⅱ",()->toast("Pause")));tools.addView(action("■",()->toast("Stop")));
        LinearLayout body=new LinearLayout(this);body.setOrientation(0);root.addView(body,new LinearLayout.LayoutParams(-1,0,1));
        hierarchy=panel("HIERARCHY");body.addView(hierarchy,new LinearLayout.LayoutParams(dp(150),-1));refreshHierarchy();
        scene=new SceneView(this);body.addView(scene,new LinearLayout.LayoutParams(0,-1,1));
        inspector=panel("INSPECTOR");body.addView(inspector,new LinearLayout.LayoutParams(dp(190),-1));refreshInspector();
        LinearLayout bottom=panel("PROJECT  /  CONSOLE");root.addView(bottom,new LinearLayout.LayoutParams(-1,dp(92)));
        LinearLayout row=new LinearLayout(this);bottom.addView(row,new LinearLayout.LayoutParams(-1,0,1));
        row.addView(action("Project",()->toast("Project asset browser")),new LinearLayout.LayoutParams(dp(90),-1));
        row.addView(action("Console",()->showConsole()),new LinearLayout.LayoutParams(dp(90),-1));
        status=label(" Ready  •  "+objects.size()+" objects",11,0xff9fb0c7);row.addView(status,new LinearLayout.LayoutParams(0,-1,1));status.setGravity(Gravity.CENTER_VERTICAL);
    }
    private void refreshHierarchy(){if(hierarchy==null)return;while(hierarchy.getChildCount()>1)hierarchy.removeViewAt(1);
        for(int i=0;i<objects.size();i++){final int index=i;TextView item=label((i==selected?"◆  ":"◇  ")+objects.get(i),12,i==selected?0xffffffff:0xffb8c6d9);item.setPadding(dp(4),dp(10),0,dp(10));hierarchy.addView(item);item.setOnClickListener(v->{selected=index;refreshHierarchy();refreshInspector();});}}
    private void refreshInspector(){if(inspector==null)return;while(inspector.getChildCount()>1)inspector.removeViewAt(1);
        if(selected<0||selected>=objects.size()){inspector.addView(label("No object selected",12,0xff9fb0c7));return;}
        TextView name=label(objects.get(selected),14,0xffffffff);name.setPadding(0,dp(12),0,dp(10));inspector.addView(name);
        inspector.addView(label("Transform",12,0xff80b8ff));
        inspector.addView(label("Position\n X  0.00   Y  0.00   Z  0.00",11,0xffc2cee0));
        inspector.addView(label("Rotation\n X  0.00   Y  0.00   Z  0.00",11,0xffc2cee0));
        inspector.addView(label("Scale\n X  1.00   Y  1.00   Z  1.00",11,0xffc2cee0));
        inspector.addView(action("Remove Object",()->removeObject()));}
    private void addObject(){objects.add("Cube "+(++objectCount));selected=objects.size()-1;refreshHierarchy();refreshInspector();if(status!=null)status.setText(" Modified  •  "+objects.size()+" objects");}
    private void removeObject(){if(selected<0||selected>=objects.size())return;objects.remove(selected);selected=objects.isEmpty()?-1:Math.min(selected,objects.size()-1);refreshHierarchy();refreshInspector();}
    private void fileMenu(){String[] choices={"Save Scene","Back to Project Manager"};new AlertDialog.Builder(this).setTitle("File").setItems(choices,(d,w)->{if(w==0)saveScene();else finish();}).show();}
    private void saveScene(){try{
        JSONObject sceneData=new JSONObject();sceneData.put("format","gmc-scene");sceneData.put("version",1);sceneData.put("name","Main");
        JSONArray arr=new JSONArray();for(String name:objects){JSONObject o=new JSONObject();o.put("name",name);arr.put(o);}sceneData.put("objects",arr);
        byte[] bytes=sceneData.toString(2).getBytes("UTF-8");
        if(projectUri==null)throw new IOException("No project folder is linked.");
        if("file".equals(projectUri.getScheme())){
            File f=new File(new File(projectUri.getPath()),"Scenes/Main.gmcscene");File parent=f.getParentFile();if(!parent.exists()&&!parent.mkdirs())throw new IOException("Cannot create Scenes folder");try(FileOutputStream out=new FileOutputStream(f)){out.write(bytes);}
        }else{
            String treeId=DocumentsContract.getTreeDocumentId(projectUri);Uri children=DocumentsContract.buildChildDocumentsUriUsingTree(projectUri,treeId);
            Uri scenes=null;try(android.database.Cursor c=getContentResolver().query(children,new String[]{DocumentsContract.Document.COLUMN_DOCUMENT_ID,DocumentsContract.Document.COLUMN_DISPLAY_NAME,DocumentsContract.Document.COLUMN_MIME_TYPE},null,null,null)){
                if(c!=null)while(c.moveToNext())if("Scenes".equals(c.getString(1))&&DocumentsContract.Document.MIME_TYPE_DIR.equals(c.getString(2)))scenes=DocumentsContract.buildDocumentUriUsingTree(projectUri,c.getString(0));
            }
            if(scenes==null)scenes=DocumentsContract.createDocument(getContentResolver(),DocumentsContract.buildDocumentUriUsingTree(projectUri,treeId),DocumentsContract.Document.MIME_TYPE_DIR,"Scenes");
            if(scenes==null)throw new IOException("Cannot create Scenes folder");
            Uri existing=null;try(android.database.Cursor c=getContentResolver().query(DocumentsContract.buildChildDocumentsUriUsingTree(projectUri,DocumentsContract.getDocumentId(scenes)),new String[]{DocumentsContract.Document.COLUMN_DOCUMENT_ID,DocumentsContract.Document.COLUMN_DISPLAY_NAME},null,null,null)){if(c!=null)while(c.moveToNext())if("Main.gmcscene".equals(c.getString(1)))existing=DocumentsContract.buildDocumentUriUsingTree(projectUri,c.getString(0));}
            Uri target=existing!=null?existing:DocumentsContract.createDocument(getContentResolver(),scenes,"application/json","Main.gmcscene");if(target==null)throw new IOException("Cannot create Main.gmcscene");
            try(OutputStream out=getContentResolver().openOutputStream(target,"wt")){if(out==null)throw new IOException("Cannot write scene");out.write(bytes);}
        }
        status.setText(" Saved  •  "+objects.size()+" objects");toast("Scene saved to project.");
    }catch(Exception e){new AlertDialog.Builder(this).setTitle("Save failed").setMessage(e.getMessage()).setPositiveButton("OK",null).show();}}
    private void showConsole(){new AlertDialog.Builder(this).setTitle("Console").setMessage("GMC Engine editor started.\nScene objects: "+objects.size()+"\nRenderer: OpenGL ES 2.0 preview.").setPositiveButton("Close",null).show();}
    private void toast(String s){Toast.makeText(this,s,Toast.LENGTH_SHORT).show();}
    private static class SceneView extends GLSurfaceView {
        private final CubeRenderer renderer;
        private float previousX,previousY;
        SceneView(Activity a){super(a);setEGLContextClientVersion(2);renderer=new CubeRenderer();setRenderer(renderer);setRenderMode(GLSurfaceView.RENDERMODE_CONTINUOUSLY);setOnTouchListener((v,e)->{if(e.getAction()==MotionEvent.ACTION_DOWN){previousX=e.getX();previousY=e.getY();return true;}if(e.getAction()==MotionEvent.ACTION_MOVE){float dx=e.getX()-previousX,dy=e.getY()-previousY;previousX=e.getX();previousY=e.getY();renderer.rotate(dx,dy);return true;}return true;});}
    }
    private static class CubeRenderer implements GLSurfaceView.Renderer {
        private final float[] vertices={-1,-1,-1, 1,-1,-1, 1,1,-1, -1,1,-1, -1,-1,1, 1,-1,1, 1,1,1, -1,1,1};
        private final short[] indices={0,1,2,0,2,3,4,6,5,4,7,6,0,4,5,0,5,1,3,2,6,3,6,7,1,5,6,1,6,2,0,3,7,0,7,4};
        private final float[] colors={0.9f,0.3f,0.25f,1, 0.2f,0.65f,0.95f,1, 0.25f,0.8f,0.5f,1, 0.95f,0.75f,0.2f,1, 0.65f,0.4f,0.9f,1, 0.2f,0.75f,0.8f,1};
        private FloatBuffer vb,cb;private java.nio.ShortBuffer ib;private int program,pos,color,mvp;private float angleX=20,angleY=30;private final float[] projection=new float[16],view=new float[16],model=new float[16],vp=new float[16],mvpMatrix=new float[16];
        CubeRenderer(){vb=ByteBuffer.allocateDirect(vertices.length*4).order(ByteOrder.nativeOrder()).asFloatBuffer();vb.put(vertices).position(0);ib=ByteBuffer.allocateDirect(indices.length*2).order(ByteOrder.nativeOrder()).asShortBuffer();ib.put(indices).position(0);cb=ByteBuffer.allocateDirect(colors.length*4).order(ByteOrder.nativeOrder()).asFloatBuffer();cb.put(colors).position(0);}
        void rotate(float x,float y){angleY+=x*.5f;angleX+=y*.5f;}
        public void onSurfaceCreated(GL10 gl,EGLConfig config){GLES20.glClearColor(.055f,.075f,.11f,1);GLES20.glEnable(GLES20.GL_DEPTH_TEST);String vs="attribute vec3 aPos;uniform mat4 uMvp;void main(){gl_Position=uMvp*vec4(aPos,1.0);}";String fs="precision mediump float;uniform vec4 uColor;void main(){gl_FragColor=uColor;}";int v=shader(GLES20.GL_VERTEX_SHADER,vs),f=shader(GLES20.GL_FRAGMENT_SHADER,fs);program=GLES20.glCreateProgram();GLES20.glAttachShader(program,v);GLES20.glAttachShader(program,f);GLES20.glLinkProgram(program);pos=GLES20.glGetAttribLocation(program,"aPos");color=GLES20.glGetUniformLocation(program,"uColor");mvp=GLES20.glGetUniformLocation(program,"uMvp");}
        private int shader(int type,String src){int s=GLES20.glCreateShader(type);GLES20.glShaderSource(s,src);GLES20.glCompileShader(s);return s;}
        public void onSurfaceChanged(GL10 gl,int w,int h){GLES20.glViewport(0,0,w,h);Matrix.perspectiveM(projection,0,45,(float)w/Math.max(1,h),.1f,100f);}
        public void onDrawFrame(GL10 gl){GLES20.glClear(GLES20.GL_COLOR_BUFFER_BIT|GLES20.GL_DEPTH_BUFFER_BIT);Matrix.setLookAtM(view,0,0,0,5,0,0,0,0,1,0);Matrix.setIdentityM(model,0);Matrix.rotateM(model,0,angleX,1,0,0);Matrix.rotateM(model,0,angleY,0,1,0);Matrix.multiplyMM(vp,0,projection,0,view,0);Matrix.multiplyMM(mvpMatrix,0,vp,0,model,0);GLES20.glUseProgram(program);GLES20.glUniformMatrix4fv(mvp,1,false,mvpMatrix,0);GLES20.glEnableVertexAttribArray(pos);GLES20.glVertexAttribPointer(pos,3,GLES20.GL_FLOAT,false,0,vb);
            for(int face=0;face<6;face++){GLES20.glUniform4f(color,colors[face*4],colors[face*4+1],colors[face*4+2],1);GLES20.glDrawElements(GLES20.GL_TRIANGLES,6,GLES20.GL_UNSIGNED_SHORT,ib.position(face*6));}ib.position(0);GLES20.glDisableVertexAttribArray(pos);}
    }
}
