package com.nexion.online;
import com.nexion.online.ui.CefOverlayManager;

import android.os.Bundle;
import android.util.Log;
import android.content.Intent;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.SurfaceView;
import android.view.View;

import android.view.ViewGroup;
import android.widget.FrameLayout;


import com.google.firebase.crashlytics.FirebaseCrashlytics;
import com.nexion.online.ui.CustomKeyboard;
import com.nexion.online.ui.LoadingScreen;
import com.nexion.online.ui.dialog.DialogManager;


// @Obfuscate // This line is commented out to prevent method renaming/removal
public class SAMP extends GTASA implements CustomKeyboard.InputListener, HeightProvider.HeightListener {
    private static final String TAG = "SAMP";
    private static SAMP instance;

    private DialogManager mDialog;

    private CustomKeyboard mKeyboard;
    private HeightProvider mHeightProvider;

    private LoadingScreen mLoadingScreen;
    private CefOverlayManager mCefOverlay;
    private boolean mMusicStarted = false;




    public static SAMP getInstance() {
        return instance;
    }

    private void showTab()
    {

    }

    private void hideTab()
    {

    }

    private void setTab(int id, String name, int score, int ping)
    {

    }

    private void clearTab()
    {

    }

    /**
     * This method is called by the native code (C++) to display the loading screen.
     * We run it on the main UI thread so animations work correctly.
     */
    private void showLoadingScreen()
    {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (mLoadingScreen != null) {
                    mLoadingScreen.show();
                }
            }
        });
    }

    /**
     * Skips straight to "Authenticating..." when the C++ finishes initialization.
     */
    private void skipToAuthenticating()
    {
        if (mLoadingScreen != null) {
            mLoadingScreen.skipToAuthenticating();
        }
    }

    /**
     * Called when the C++ finishes loading the game resources.
     */
    private void onGameReady()
    {
        if (mLoadingScreen != null) {
            mLoadingScreen.onGameReady();
        }
    }

    /**
     * Called when the C++ starts the network connection.
     */
    private void onNetworkReady()
    {
        if (mLoadingScreen != null) {
            mLoadingScreen.onNetworkReady();
        }
    }

    /**
     * This method is called by the native code (C++) to hide the loading screen.
     */
    private void hideLoadingScreen()
    {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (mLoadingScreen != null) {
                    mLoadingScreen.stopMusic();
                    mLoadingScreen.hide();
                }
            }
        });
    }

    /**
     * Updates the loading status text. Called by the native code (C++).
     */
    private void updateLoadingStatus(final String status)
    {
        if (mLoadingScreen != null) {
            mLoadingScreen.updateStatus(status);
        }
    }

    /**
     * Starts the automatic loading status sequence.
     */
    private void startLoadingSequence()
    {
        if (mLoadingScreen != null) {
            mLoadingScreen.startLoadingSequence();
        }
    }

    /**
     * Sets the music playlist and starts playing. Called by the native code (C++).
     */
    private void setMusicPlaylist(final String[] tracks, final String title)
    {
        if (mLoadingScreen != null) {
            mLoadingScreen.setPlaylist(tracks, title);
        }
    }

    /**
     * Stops the loading screen music. Called by the native code (C++).
     */
    private void stopLoadingMusic()
    {
        if (mLoadingScreen != null) {
            mLoadingScreen.stopMusic();
        }
    }

    public void setPauseState(boolean pause) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (pause) {
                    mDialog.hideWithoutReset();
                }
                else {
                    if(mDialog.isShow)
                        mDialog.showWithOldContent();
                }
            }
        });
    }



    public void exitGame(){
        FirebaseCrashlytics.getInstance().setCrashlyticsCollectionEnabled(false);

        finishAndRemoveTask();
        System.exit(0);
    }

    /**
     * Called by the native code (C++) when the player taps
     * "CLICK HERE TO RESTART" on the lost connection screen.
     * Returns to the launcher's home screen.
     */
    public void goToLauncher(){
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    // Hide the game surface and make the window black BEFORE
                    // opening the launcher: prevents the last GTA frame (still
                    // rendering) from appearing behind the home screen.
                    try {
                        android.view.SurfaceView surfaceView = GetSurfaceView();
                        if (surfaceView != null) {
                            surfaceView.setVisibility(android.view.View.GONE);
                        }
                        getWindow().setBackgroundDrawable(new android.graphics.drawable.ColorDrawable(android.graphics.Color.BLACK));
                    } catch (Exception ignored) {
                    }

                    // Bring the MainActivity (launcher home screen) to the top.
                    Intent launcherIntent = new Intent(SAMP.this, com.nexion.launcher.activity.MainActivity.class);
                    launcherIntent.addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP | Intent.FLAG_ACTIVITY_NEW_TASK);
                    startActivity(launcherIntent);

                    // Kill the process IMMEDIATELY, before onDestroy runs the
                    // GTASA native cleanup (systemCleanup -> cleanup() destroys the
                    // EGL event queue mutex while the NVEvent thread is still
                    // waiting for events -> pthread_mutex_lock on destroyed mutex ->
                    // SIGABRT). The original exitGame() never crashed precisely
                    // because it calls System.exit(0) before the cleanup. Android
                    // restores the MainActivity (launcher) when the process returns.
                    finishAndRemoveTask();
                    System.exit(0);
                } catch (Exception e) {
                    Log.e(TAG, "Error returning to launcher: " + e.getMessage());
                }
            }
        });
    }

    public void showDialog(int dialogId, int dialogTypeId, byte[] bArr, byte[] bArr2, byte[] bArr3, byte[] bArr4) {
        final String caption = new String(bArr);
        final String content = new String(bArr2);
        final String leftBtnText = new String(bArr3);
        final String rightBtnText = new String(bArr4);
        runOnUiThread(() -> { this.mDialog.show(dialogId, dialogTypeId, caption, content, leftBtnText, rightBtnText); });
    }

    public void showEditObject()
    {
        Log.d("SAMP_JNI_FIX", "showEditObject() called from native code. Doing nothing.");
    }

    public void hideEditObject()
    {
        Log.d("SAMP_JNI_FIX", "hideEditObject() called from native code. Doing nothing.");
    }

    // Native functions that need empty counterparts in Java
public void dispatchCefEvent(String jsonPayload) { if (mCefOverlay != null) { mCefOverlay.dispatchEvent(jsonPayload); } }
public void onMarkers(String s) { if (mCefOverlay != null) mCefOverlay.setMarkers(s); }
private native void nativeSendCefAction(String action, String payload);
    private native void onInputEnd(byte[] str);

    // Empty methods to satisfy native calls
    private void showKeyboard()
    {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Log.d("AXL", "showKeyboard()");
                mKeyboard.ShowInputLayout();
            }
        });
    }

    private void hideKeyboard()
    {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                mKeyboard.HideInputLayout();
            }
        });
    }

    public void OnInputEnd(String str) {
        // This function is potentially called by a UI element, which then calls the native onInputEnd
        byte[] toReturn = str.getBytes();

        try {
            onInputEnd(toReturn);
        }
        catch (UnsatisfiedLinkError e5) {
            Log.e(TAG, e5.getMessage());
        }
    }


    @Override
    public void onCreate(Bundle savedInstanceState) {

        Log.i(TAG, "**** onCreate");
        super.onCreate(savedInstanceState);

        //if(!SignatureChecker.isSignatureValid(this, getPackageName()))
        //{
        //Toast.makeText(this, "Use original launcher! No remake", Toast.LENGTH_LONG).show();
        //return;
        //}

        //mHeightProvider = new HeightProvider(this);

        mDialog = new DialogManager(this);

        mKeyboard = new CustomKeyboard(this);

        mLoadingScreen = new LoadingScreen(this);
mCefOverlay = new CefOverlayManager(this, (action, payload) -> { nativeSendCefAction(action, payload); }); /* mCefOverlay.attach(); */

        // --- The final solution is here ---
        // As soon as the activity is created, we display the loading screen.
        // We no longer wait for the call coming from C++.
        showLoadingScreen();

        // Starts the background music automatically
        // The playlist will be configured by the C++ when the resources are ready
        // For now, we just update the initial status
        if (mLoadingScreen != null) {
            mLoadingScreen.updateStatus(LoadingScreen.STATUS_RESOURCES);
        }

        instance = this;

        try {
            initializeSAMP();
        } catch (UnsatisfiedLinkError e5) {
            Log.e(TAG, e5.getMessage());
        }



    }

    private native void initializeSAMP();



    @Override
    public void onStart() {
        Log.i(TAG, "**** onStart");
        super.onStart();
    }

    @Override
    public void onRestart() {
        Log.i(TAG, "**** onRestart");
        super.onRestart();
    }

    @Override
    public void onResume() {
        Log.i(TAG, "**** onResume");
        super.onResume();
        //mHeightProvider.init(view);
    }

    @Override
    public void onPostResume() {
        super.onPostResume();
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
    }

    @Override
    public void onRequestPermissionsResult(
            int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
    }

    @Override
    public void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
    }

    @Override
    public void onUserLeaveHint() {
        super.onUserLeaveHint();
    }

    @Override
    public void onTrimMemory(int level) {
        super.onTrimMemory(level);
    }

    public native void onEventBackPressed();

    @Override
    public void onBackPressed() {
        super.onBackPressed();
        onEventBackPressed();
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        if(keyCode == KeyEvent.KEYCODE_BACK)
        {
            onEventBackPressed();
        }
        return super.onKeyDown(keyCode, event);
    }

    @Override
    public void onPause() {
        Log.i(TAG, "**** onPause");
        super.onPause();
    }

    @Override
    public void onStop() {
        Log.i(TAG, "**** onStop");
        super.onStop();
    }

    @Override
    public void onDestroy() {
if (mCefOverlay != null) { mCefOverlay.destroy(); }
        Log.i(TAG, "**** onDestroy");
        if (mLoadingScreen != null) {
            mLoadingScreen.releaseMusic();
        }
        super.onDestroy();
    }

    @Override
    public void onHeightChanged(int orientation, int height) {
        //mDialog.onHeightChanged(height);
    }

    public void setKeyboardOffset(int offset) {
        nativeSetKeyboardOffset(offset);
    }

    private native void nativeSetKeyboardOffset(int offset);

    public void updateKeyboardInput(String text) {
        nativeUpdateKeyboardInput(text);
    }

    private native void nativeUpdateKeyboardInput(String text);



}