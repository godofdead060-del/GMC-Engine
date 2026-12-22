package com.gmc.engine;

import android.app.NativeActivity;
import android.content.Intent;
import android.net.Uri;
import android.database.Cursor;
import android.provider.OpenableColumns;
import android.os.Bundle;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;

public final class MainActivity extends NativeActivity {
    private static final int REQUEST_MODEL = 7314;
    private static final int REQUEST_PROJECT = 7316;
    private static native void nativeOnModelPicked(String path);
    private static native void nativeOnTexturePicked(String path);
    private static native void nativeOnProjectPicked(String path);
    private static native void nativeOnTextEntry(int field, String value);

    // The editor is a landscape, touch-first workspace. Keep Android's status
    // and navigation bars from covering the top toolbar or right-side panels.
    private void applyImmersiveEditorMode() {
        final int flags = android.view.View.SYSTEM_UI_FLAG_FULLSCREEN
                | android.view.View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | android.view.View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | android.view.View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | android.view.View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | android.view.View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION;
        getWindow().getDecorView().setSystemUiVisibility(flags);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        applyImmersiveEditorMode();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) applyImmersiveEditorMode();
    }

    public void showTextEntry(int field, String initialValue) {
        runOnUiThread(() -> {
            final android.widget.EditText edit = new android.widget.EditText(this);
            edit.setSingleLine(true);
            edit.setText(initialValue == null ? "" : initialValue);
            edit.setSelection(edit.length());
            edit.setTextSize(18.0f);
            edit.setPadding(28, 20, 28, 20);
            new android.app.AlertDialog.Builder(this)
                    .setTitle(field == 1 ? "Filter Projects" : "Project Name")
                    .setView(edit)
                    .setPositiveButton("DONE", (dialog, which) ->
                            nativeOnTextEntry(field, edit.getText().toString()))
                    .setNegativeButton("CANCEL", null)
                    .setOnDismissListener(dialog -> applyImmersiveEditorMode())
                    .show();
            edit.requestFocus();
        });
    }

    public void openModelPicker() {
        runOnUiThread(() -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");
            intent.putExtra(Intent.EXTRA_MIME_TYPES, new String[]{"model/obj", "model/stl", "model/gltf+json", "model/gltf-binary", "application/octet-stream", "text/plain"});
            startActivityForResult(intent, REQUEST_MODEL);
        });
    }

    public void openProjectPicker() {
        runOnUiThread(() -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");
            startActivityForResult(intent, REQUEST_PROJECT);
        });
    }

    public void openTexturePicker() {
        runOnUiThread(() -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("image/*");
            startActivityForResult(intent, REQUEST_MODEL + 1);
        });
    }

    private String getDisplayName(Uri uri) {
        try (Cursor cursor = getContentResolver().query(uri, null, null, null, null)) {
            if (cursor != null && cursor.moveToFirst()) {
                int index = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (index >= 0) return cursor.getString(index);
            }
        } catch (Exception ignored) { }
        return "model.obj";
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if ((requestCode != REQUEST_MODEL && requestCode != REQUEST_MODEL + 1 && requestCode != REQUEST_PROJECT) || resultCode != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        if (requestCode == REQUEST_PROJECT) {
            String name = getDisplayName(uri).replaceAll("[^A-Za-z0-9._-]", "_");
            if (!name.toLowerCase(java.util.Locale.ROOT).endsWith(".gmcproj")) {
                android.util.Log.w("GMC", "Select a GMC project file (.gmcproj)");
                return;
            }
            try (InputStream input = getContentResolver().openInputStream(uri)) {
                if (input == null) return;
                File directory = new File(getFilesDir(), "Projects");
                if (!directory.exists() && !directory.mkdirs()) throw new java.io.IOException("Cannot create project folder");
                File destination = new File(directory, name);
                try (FileOutputStream output = new FileOutputStream(destination)) {
                    byte[] buffer = new byte[8192]; int count; long total = 0;
                    while ((count = input.read(buffer)) != -1) { total += count; if (total > 1024 * 1024) throw new java.io.IOException("Project file is too large"); output.write(buffer, 0, count); }
                }
                nativeOnProjectPicked(destination.getAbsolutePath());
            } catch (Exception exception) { android.util.Log.e("GMC", "Unable to open GMC project", exception); }
            return;
        }
        if (requestCode == REQUEST_MODEL + 1) {
            try (InputStream input = getContentResolver().openInputStream(uri)) {
                android.graphics.Bitmap bitmap = android.graphics.BitmapFactory.decodeStream(input);
                if (bitmap == null) return;
                int width=bitmap.getWidth(),height=bitmap.getHeight();
                if ((long)width*height > 16L*1024L*1024L) { bitmap.recycle(); return; }
                int[] pixels=new int[width*height];bitmap.getPixels(pixels,0,width,0,0,width,height);bitmap.recycle();
                File directory=new File(getFilesDir(),"Assets/Textures");if(!directory.exists()&&!directory.mkdirs())throw new java.io.IOException("Cannot create texture asset folder");
                File destination=new File(directory,System.currentTimeMillis()+".rgba");
                try(java.io.DataOutputStream output=new java.io.DataOutputStream(new FileOutputStream(destination))){
                    output.writeInt(width);output.writeInt(height);
                    for(int pixel:pixels){output.writeByte((pixel>>16)&255);output.writeByte((pixel>>8)&255);output.writeByte(pixel&255);output.writeByte((pixel>>>24)&255);}
                }
                nativeOnTexturePicked(destination.getAbsolutePath());
            } catch(Exception exception){android.util.Log.e("GMC","Unable to import texture",exception);}
            return;
        }
        try (InputStream input = getContentResolver().openInputStream(uri)) {
            if (input == null) return;
            File directory = new File(getFilesDir(), "Assets/Models");
            if (!directory.exists() && !directory.mkdirs()) throw new java.io.IOException("Cannot create model asset folder");
            String displayName = getDisplayName(uri).replaceAll("[^A-Za-z0-9._-]", "_");
            String extension = displayName.toLowerCase(java.util.Locale.ROOT);
            if (!(extension.endsWith(".obj") || extension.endsWith(".stl") ||
                    extension.endsWith(".ply") || extension.endsWith(".gltf") ||
                    extension.endsWith(".glb"))) {
                android.util.Log.w("GMC", "Supported model formats: .obj, .stl, .ply, .gltf and .glb. Selected: " + displayName);
                return;
            }
            File destination = new File(directory, System.currentTimeMillis() + "_" + displayName);
            try (FileOutputStream output = new FileOutputStream(destination)) {
                byte[] buffer = new byte[16384];
                int count;
                long total = 0;
                while ((count = input.read(buffer)) != -1) {
                    total += count;
                    output.write(buffer, 0, count);
                }
                if (total == 0) {
                    destination.delete();
                    android.util.Log.w("GMC", "Selected model file is empty");
                    return;
                }
            }
            nativeOnModelPicked(destination.getAbsolutePath());
        } catch (Exception exception) {
            android.util.Log.e("GMC", "Unable to import selected model", exception);
        }
    }
}
