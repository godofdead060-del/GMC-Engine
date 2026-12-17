package com.gmc.engine;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.provider.DocumentsContract;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.widget.*;
import org.json.JSONArray;
import org.json.JSONObject;
import java.io.*;
import java.text.SimpleDateFormat;
import java.util.*;

public class MainActivity extends Activity {
    private static final int PICK_PROJECT=41;
    private static final String PREF="gmc_project_manager";
    private LinearLayout root, recentList;
    private EditText nameInput;
    private String pendingAction="open";
    private final ArrayList<JSONObject> recent=new ArrayList<>();

    @Override public void onCreate(Bundle b){super.onCreate(b);getWindow().setStatusBarColor(0xff101827);getWindow().setNavigationBarColor(0xff101827);showHome();}
    private int dp(float v){return (int)(v*getResources().getDisplayMetrics().density+.5f);}
    private TextView text(String s,int size,int color){TextView t=new TextView(this);t.setText(s);t.setTextSize(size);t.setTextColor(color);return t;}
    private GradientDrawableBg bg(int color,int radius){return new GradientDrawableBg(color,dp(radius));}
    private void base(){root=new LinearLayout(this);root.setOrientation(1);root.setPadding(dp(22),dp(18),dp(22),dp(18));root.setBackgroundColor(0xff101827);ScrollView sc=new ScrollView(this);sc.addView(root);setContentView(sc);}
    private void heading(String title,String sub){TextView t=text(title,28,0xffffffff);t.setTypeface(null,1);root.addView(t);TextView st=text(sub,13,0xffaab7cc);LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(-1,-2);p.topMargin=dp(5);p.bottomMargin=dp(22);root.addView(st,p);}
    private void section(String s){TextView t=text(s,16,0xffe6edf7);t.setTypeface(null,1);LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(-1,-2);p.topMargin=dp(14);p.bottomMargin=dp(9);root.addView(t,p);}
    private Button button(String label,Runnable action){Button b=new Button(this);b.setText(label);b.setAllCaps(false);b.setTextColor(0xffffffff);b.setBackground(bg(0xff24344d,14));LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(-1,dp(52));p.bottomMargin=dp(9);root.addView(b,p);b.setOnClickListener(v->action.run());return b;}
    private void showHome(){base();heading("GMC ENGINE","GAME DEVELOPMENT ENVIRONMENT  •  PROJECT MANAGER");
        button("＋   Create New Project",()->showCreate());
        button("↧   Import Existing Project",()->pick("import"));
        button("▣   Open Existing Project",()->pick("open"));
        section("RECENT PROJECTS");recentList=new LinearLayout(this);recentList.setOrientation(1);root.addView(recentList);loadRecent();
        if(recent.isEmpty()){TextView empty=text("No recent projects yet. Create or import a project to get started.",14,0xff8796ad);empty.setPadding(dp(4),dp(12),dp(4),dp(12));recentList.addView(empty);}
        TextView foot=text("GMC Engine  •  Android",11,0xff718198);foot.setGravity(Gravity.CENTER);LinearLayout.LayoutParams fp=new LinearLayout.LayoutParams(-1,-2);fp.topMargin=dp(25);root.addView(foot,fp);
    }
    private void showCreate(){base();heading("CREATE PROJECT","Choose a name and starter template.");section("PROJECT NAME");nameInput=new EditText(this);nameInput.setSingleLine(true);nameInput.setTextColor(-1);nameInput.setHintTextColor(0xff8796ad);nameInput.setHint("My Awesome Game");nameInput.setPadding(dp(14),0,dp(14),0);nameInput.setBackground(bg(0xff1c293b,12));root.addView(nameInput,new LinearLayout.LayoutParams(-1,dp(52)));
        section("STARTER TEMPLATE");final String[] templates={"3D Project","2D Project","Empty Project"};final int[] chosen={0};RadioGroup group=new RadioGroup(this);for(int i=0;i<templates.length;i++){RadioButton r=new RadioButton(this);r.setText(templates[i]);r.setTextColor(-1);r.setId(i+1);group.addView(r);if(i==0)r.setChecked(true);}group.setOnCheckedChangeListener((g,id)->chosen[0]=id-1);root.addView(group);
        section("PROJECT LOCATION");TextView loc=text("App storage / Documents / GMCProjects",12,0xffaab7cc);root.addView(loc);
        button("Create Project",()->createProject(nameInput.getText().toString(),templates[chosen[0]]));button("Back",()->showHome());
    }
    private void createProject(String raw,String template){String n=raw.trim();if(n.isEmpty()){nameInput.setError("Enter a project name");return;}if(n.contains("/")||n.indexOf(92)>=0||n.contains(":")||n.contains("*")||n.contains("?")||n.indexOf(34)>=0||n.contains("<")||n.contains(">")||n.contains("|")){nameInput.setError("Use a simple project name");return;}
        File base=getExternalFilesDir("GMCProjects");if(base==null)base=new File(getFilesDir(),"GMCProjects");File dir=new File(base,n);if(dir.exists()){nameInput.setError("A project with this name already exists");return;}
        try{if(!dir.mkdirs())throw new IOException("Cannot create project folder");new File(dir,"Assets").mkdirs();new File(dir,"Scenes").mkdirs();new File(dir,"Scripts").mkdirs();new File(dir,"Config").mkdirs();
            JSONObject meta=new JSONObject();meta.put("format","gmc-project");meta.put("version",1);meta.put("name",n);meta.put("template",template);meta.put("created",System.currentTimeMillis());write(new File(dir,"project.gmcproject"),meta.toString(2));
            JSONObject scene=new JSONObject();scene.put("format","gmc-scene");scene.put("version",1);scene.put("name","Main");scene.put("objects",new JSONArray());write(new File(dir,"Scenes/Main.gmcscene"),scene.toString(2));
            addRecent(n,dir.getAbsolutePath(),template);launchEditor(Uri.fromFile(dir),n);
        }catch(Exception e){new AlertDialog.Builder(this).setTitle("Project creation failed").setMessage(e.getMessage()).setPositiveButton("OK",null).show();}
    }
    private void write(File f,String s)throws Exception{try(FileOutputStream o=new FileOutputStream(f)){o.write(s.getBytes("UTF-8"));}}
    private void pick(String action){pendingAction=action;Intent i=new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_WRITE_URI_PERMISSION|Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);startActivityForResult(i,PICK_PROJECT);}
    @Override protected void onActivityResult(int req,int res,Intent data){super.onActivityResult(req,res,data);if(req!=PICK_PROJECT||res!=RESULT_OK||data==null||data.getData()==null)return;Uri u=data.getData();try{getContentResolver().takePersistableUriPermission(u,data.getFlags()&(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_WRITE_URI_PERMISSION));}catch(Exception ignored){}
        String projectName=displayName(u);
        if(!validateProjectFolder(u)){
            new AlertDialog.Builder(this).setTitle("Invalid GMC project")
                .setMessage("This folder does not contain a valid project.gmcproject file. Choose a GMC project folder.")
                .setPositiveButton("OK",null).show();
            return;
        }
        String template="import".equals(pendingAction)?"Imported":"";
        addRecent(projectName,u.toString(),template);
        launchEditor(u,projectName);
    }
    private boolean validateProjectFolder(Uri treeUri){
        if("file".equals(treeUri.getScheme())){
            File marker=new File(treeUri.getPath(),"project.gmcproject");
            if(!marker.isFile())return false;
            try(FileInputStream in=new FileInputStream(marker)){
                ByteArrayOutputStream out=new ByteArrayOutputStream();
                byte[] buffer=new byte[4096];int count;
                while((count=in.read(buffer))!=-1)out.write(buffer,0,count);
                JSONObject meta=new JSONObject(out.toString("UTF-8"));
                return "gmc-project".equals(meta.optString("format")) && meta.optInt("version",0)>=1;
            }catch(Exception ignored){return false;}
        }
        Cursor cursor=null;
        try{
            String treeId=DocumentsContract.getTreeDocumentId(treeUri);
            Uri children=DocumentsContract.buildChildDocumentsUriUsingTree(treeUri,treeId);
            cursor=getContentResolver().query(children,
                new String[]{DocumentsContract.Document.COLUMN_DOCUMENT_ID,DocumentsContract.Document.COLUMN_DISPLAY_NAME,DocumentsContract.Document.COLUMN_MIME_TYPE},
                null,null,null);
            if(cursor==null)return false;
            while(cursor.moveToNext()){
                if("project.gmcproject".equals(cursor.getString(1))){
                    Uri marker=DocumentsContract.buildDocumentUriUsingTree(treeUri,cursor.getString(0));
                    try(InputStream in=getContentResolver().openInputStream(marker)){
                        if(in==null)return false;
                        ByteArrayOutputStream out=new ByteArrayOutputStream();
                        byte[] buffer=new byte[4096];int count;
                        while((count=in.read(buffer))!=-1)out.write(buffer,0,count);
                        JSONObject meta=new JSONObject(out.toString("UTF-8"));
                        return "gmc-project".equals(meta.optString("format")) && meta.optInt("version",0)>=1;
                    }
                }
            }
        }catch(Exception ignored){}finally{if(cursor!=null)cursor.close();}
        return false;
    }
    private String displayName(Uri u){String p=u.getLastPathSegment();if(p==null||p.isEmpty())p="GMC Project";int x=p.lastIndexOf(':');return x>=0?p.substring(x+1):p;}
    private void addRecent(String n,String path,String template){try{JSONArray a=new JSONArray();JSONObject o=new JSONObject();o.put("name",n);o.put("path",path);o.put("template",template);o.put("opened",System.currentTimeMillis());a.put(o);for(JSONObject old:recent){if(!path.equals(old.optString("path"))&&a.length()<9)a.put(old);}getSharedPreferences(PREF,0).edit().putString("recent",a.toString()).apply();}catch(Exception ignored){}}
    private void loadRecent(){recent.clear();try{JSONArray a=new JSONArray(getSharedPreferences(PREF,0).getString("recent","[]"));for(int i=0;i<a.length();i++)recent.add(a.getJSONObject(i));}catch(Exception ignored){}
        for(JSONObject o:recent){String n=o.optString("name","Project"),p=o.optString("path");LinearLayout row=new LinearLayout(this);row.setOrientation(0);row.setGravity(Gravity.CENTER_VERTICAL);row.setPadding(dp(12),dp(7),dp(8),dp(7));row.setBackground(bg(0xff1b293b,12));LinearLayout.LayoutParams rp=new LinearLayout.LayoutParams(-1,dp(62));rp.bottomMargin=dp(7);recentList.addView(row,rp);TextView label=text(n+"\n"+p,12,0xffe6edf7);label.setMaxLines(2);row.addView(label,new LinearLayout.LayoutParams(0,-2,1));Button open=new Button(this);open.setText("Open");open.setAllCaps(false);open.setTextColor(-1);open.setOnClickListener(v->{Uri u=Uri.parse(p);if("file".equals(u.getScheme()))u=Uri.fromFile(new File(u.getPath()));if(!validateProjectFolder(u)){new AlertDialog.Builder(this).setTitle("Project unavailable").setMessage("This recent location is no longer a valid GMC project.").setPositiveButton("OK",null).show();return;}launchEditor(u,n);});row.addView(open);}}
    private void launchEditor(Uri uri,String name){addRecent(name,uri.toString(),"");Intent i=new Intent(this,android.app.NativeActivity.class);i.setData(uri);i.putExtra("gmc.project.name",name);i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_WRITE_URI_PERMISSION);try{startActivity(i);}catch(Exception e){new AlertDialog.Builder(this).setTitle("Cannot open editor").setMessage(e.getMessage()).setPositiveButton("OK",null).show();}}
    private static class GradientDrawableBg extends android.graphics.drawable.GradientDrawable{GradientDrawableBg(int c,int r){setColor(c);setCornerRadius(r);}}
}
