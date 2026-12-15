package com.gmc.engine;

import android.app.NativeActivity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;

public final class MainActivity extends NativeActivity {
    private static final int REQUEST_MODEL = 7314;
    private static native void nativeOnModelPicked(String path);
    private static native void nativeOnTexturePicked(String path);

    public void openModelPicker() {
        runOnUiThread(() -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");
            startActivityForResult(intent, REQUEST_MODEL);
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

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if ((requestCode != REQUEST_MODEL && requestCode != REQUEST_MODEL + 1) || resultCode != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        if (requestCode == REQUEST_MODEL + 1) {
            try (InputStream input = getContentResolver().openInputStream(uri)) {
                android.graphics.Bitmap bitmap = android.graphics.BitmapFactory.decodeStream(input);
                if (bitmap == null) return;
                int width=bitmap.getWidth(),height=bitmap.getHeight();
                if ((long)width*height > 16L*1024L*1024L) { bitmap.recycle(); return; }
                int[] pixels=new int[width*height];bitmap.getPixels(pixels,0,width,0,0,width,height);bitmap.recycle();
                File destination=new File(getCacheDir(),"gmc_import.rgba");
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
            File destination = new File(getCacheDir(), "gmc_import.obj");
            try (FileOutputStream output = new FileOutputStream(destination)) {
                byte[] buffer = new byte[16384];
                int count;
                while ((count = input.read(buffer)) != -1) output.write(buffer, 0, count);
            }
            nativeOnModelPicked(destination.getAbsolutePath());
        } catch (Exception exception) {
            android.util.Log.e("GMC", "Unable to import selected OBJ", exception);
        }
    }
}
