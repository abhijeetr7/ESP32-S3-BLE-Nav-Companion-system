package com.navcompanion.app

import android.Manifest
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.media.AudioManager
import android.media.session.MediaController
import android.media.session.MediaSessionManager
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import android.telephony.TelephonyCallback
import android.telephony.TelephonyManager
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.EventChannel
import io.flutter.plugin.common.MethodChannel

/**
 * Nav Companion — Android side.
 *
 * Channels (all optional; iOS / other platforms simply never listen):
 *   navcompanion/notifications  EventChannel   nav notifications from [NotificationSnifferService]
 *   navcompanion/media          EventChannel   media metadata + position ticks
 *   navcompanion/telephony      EventChannel   call state (ringing/offhook/idle + name when known)
 *   navcompanion/commands       MethodChannel  sendMediaButton / answerCall / declineCall /
 *                                             hasNotificationAccess / openNotificationSettings /
 *                                             requestCallPermissions
 */
class MainActivity : FlutterActivity() {
    private val mediaBridge = MediaBridge()

    override fun configureFlutterEngine(flutterEngine: FlutterEngine) {
        super.configureFlutterEngine(flutterEngine)
        val m = flutterEngine.dartExecutor.binaryMessenger

        EventChannel(m, "navcompanion/notifications")
            .setStreamHandler(NotificationSnifferService.streamHandler)
        EventChannel(m, "navcompanion/media")
            .setStreamHandler(mediaBridge.streamHandler)
        EventChannel(m, "navcompanion/telephony")
            .setStreamHandler(CallMonitor.handler)

        MethodChannel(m, "navcompanion/commands").setMethodCallHandler { call, result ->
            when (call.method) {
                "sendMediaButton" -> {
                    // argument is the MediaButton value (§10.2), passed positionally
                    val button = call.arguments() as? Int
                    result.success(button != null && mediaBridge.sendMediaButton(button))
                }
                "answerCall" -> { result.success(CallMonitor.answer(this)) }
                "declineCall" -> { result.success(CallMonitor.decline(this)) }
                "hasNotificationAccess" ->
                    result.success(hasNotificationAccess())
                "openNotificationSettings" -> {
                    startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS))
                    result.success(true)
                }
                "requestCallPermissions" -> {
                    requestPermissions(arrayOf(
                        Manifest.permission.READ_PHONE_STATE,
                        Manifest.permission.ANSWER_PHONE_CALLS), 10)
                    result.success(true)
                }
                else -> result.notImplemented()
            }
        }

        mediaBridge.start(this)
        CallMonitor.start(this)
    }

    override fun onDestroy() {
        mediaBridge.stop()
        super.onDestroy()
    }

    private fun hasNotificationAccess(): Boolean {
        val cn = ComponentName(this, NotificationSnifferService::class.java)
        return Settings.Secure.getString(contentResolver, "enabled_notification_listeners")
            ?.contains(cn.flattenToString()) == true
    }
}

/**
 * Media session bridge.
 *
 * MediaSessionManager.getActiveSessions() is allowed because the
 * NotificationListenerService is enabled (its component name is passed in).
 * A 2 s refresher keeps the "active" controller current; a 1 s ticker
 * re-sends the playback position while playing so the device's progress
 * bar advances (docs/BLE_PROTOCOL.md §2.5).
 */
class MediaBridge {
    val streamHandler = object : EventChannel.StreamHandler {
        override fun onListen(args: Any?, events: EventChannel.EventSink?) {
            sink = events
        }
        override fun onCancel(args: Any?) { sink = null }
    }

    private var sink: EventChannel.EventSink? = null
    private var manager: MediaSessionManager? = null
    private var componentName: ComponentName? = null
    private var controller: MediaController? = null
    private var callback: MediaController.Callback? = null
    private val mainHandler = android.os.Handler(android.os.Looper.getMainLooper())
    private val refresher = object : Runnable {
        override fun run() {
            refreshSessions()
            mainHandler.postDelayed(this, 2000)
        }
    }
    private val ticker = object : Runnable {
        override fun run() {
            emitState()
            mainHandler.postDelayed(this, 1000)
        }
    }

    fun start(context: Context) {
        manager = context.getSystemService(Context.MEDIA_SESSION_SERVICE) as MediaSessionManager
        componentName = ComponentName(context, NotificationSnifferService::class.java)
        mainHandler.post(refresher)
        mainHandler.postDelayed(ticker, 1000)
    }

    fun stop() {
        mainHandler.removeCallbacksAndMessages(null)
        detachController()
    }

    private fun detachController() {
        callback?.let { controller?.unregisterCallback(it) }
        callback = null
    }

    private fun refreshSessions() {
        val manager = manager ?: return
        val cn = componentName ?: return
        val sessions = try {
            manager.getActiveSessions(cn)
        } catch (e: SecurityException) {
            return // notification access not (yet) granted
        }
        val best = sessions.firstOrNull { it.playbackState?.state == 3 /* PLAYING */ }
            ?: sessions.firstOrNull { it.playbackState != null }
            ?: return
        if (best !== controller) {
            detachController()
            controller = best
            callback = object : MediaController.Callback() {
                override fun onPlaybackStateChanged(state: android.media.session.PlaybackState?) {
                    emitState()
                }
                override fun onMetadataChanged(metadata: android.media.MediaMetadata?) {
                    emitState()
                }
            }
            controller?.registerCallback(callback!!)
        }
        emitState()
    }

    private fun emitState() {
        val c = controller ?: return
        val state = when (c.playbackState?.state) {
            3 -> "playing"
            2 -> "paused"    // PAUSED
            4, 5 -> "paused" // FAST_FORWARDING / REWINDING
            6 -> "paused"    // BUFFERING -> UI treats as paused-ish
            8 -> "paused"     // STOPPED keeps last metadata on the device
            else -> "stopped"
        }
        val meta = c.metadata ?: return
        val pos = c.playbackState?.position ?: 0L
        sink?.let {
            mainHandler.post {
                it.success(mapOf(
                    "state" to state,
                    "title" to (meta.getString(android.media.MediaMetadata.METADATA_KEY_TITLE) ?: ""),
                    "artist" to (meta.getString(android.media.MediaMetadata.METADATA_KEY_ARTIST)
                        ?: meta.getString(android.media.MediaMetadata.METADATA_KEY_ALBUM_ARTIST)
                        ?: ""),
                    "durationMs" to (meta.getLong(android.media.MediaMetadata.METADATA_KEY_DURATION)),
                    "positionMs" to pos
                ))
            }
        }
    }

    /** Button values mirror protocol.dart MediaButton (§10.2). */
    fun sendMediaButton(button: Int): Boolean {
        val c = controller ?: return false
        val tc = c.transportControls
        when (button) {
            0 -> { // play/pause
                if (c.playbackState?.state == 3) tc.pause() else tc.play()
            }
            1 -> tc.skipToNext()
            2 -> tc.skipToPrevious()
            3, 4 -> { // volume up/down: system volume, always works
                val am = c.context.getSystemService(Context.AUDIO_SERVICE) as AudioManager
                am.adjustStreamVolume(AudioManager.STREAM_MUSIC,
                    if (button == 3) AudioManager.ADJUST_RAISE else AudioManager.ADJUST_LOWER,
                    AudioManager.FLAG_SHOW_UI)
            }
            5 -> tc.stop()
            else -> return false
        }
        return true
    }
}

/**
 * Call monitoring. Android 31+ delivers the state only (no number), so the
 * caller name is best-effort: the dialer's "incoming call" notification is
 * forwarded as a telephony event too (see [NotificationSnifferService]).
 */
object CallMonitor {
    val handler = object : EventChannel.StreamHandler {
        override fun onListen(args: Any?, events: EventChannel.EventSink?) { sink = events }
        override fun onCancel(args: Any?) { sink = null }
    }
    private var sink: EventChannel.EventSink? = null
    private val mainHandler = android.os.Handler(android.os.Looper.getMainLooper())

    fun start(context: Context) {
        val tm = context.getSystemService(Context.TELEPHONY_SERVICE) as TelephonyManager
        // No READ_PHONE_STATE yet: the events stay empty until the user
        // grants it (Settings screen -> "Request").
        if (context.checkSelfPermission(Manifest.permission.READ_PHONE_STATE)
            != android.content.pm.PackageManager.PERMISSION_GRANTED) {
            return
        }
        if (Build.VERSION.SDK_INT >= 31) {
            // direct executor is fine: emit() re-posts to the main handler
            tm.registerTelephonyCallback({ it.run() },
                object : TelephonyCallback(), TelephonyCallback.CallStateListener {
                    override fun onCallStateChanged(state: Int) {
                        emit(state)
                    }
                })
        } else {
            @Suppress("DEPRECATION")
            tm.listen(object : android.telephony.PhoneStateListener() {
                @Deprecated("Deprecated in Java")
                override fun onCallStateChanged(state: Int, phoneNumber: String?) {
                    // pre-31: phoneNumber is available with READ_PHONE_STATE
                    emit(state, phoneNumber)
                }
            }, android.telephony.PhoneStateListener.LISTEN_CALL_STATE)
        }
    }

    fun emit(state: Int, number: String? = null, name: String? = null) {
        val s = when (state) {
            0 -> "idle"
            1 -> "ringing"
            2 -> "offhook"
            else -> "idle"
        }
        sink?.let {
            mainHandler.post { it.success(mapOf("state" to s, "number" to (number ?: ""), "name" to (name ?: ""))) }
        }
    }

    fun answer(context: Context): Boolean {
        if (Build.VERSION.SDK_INT >= 26) {
            return try {
                context.getSystemService(android.telecom.TelecomManager::class.java)
                    .acceptRingingCall()
                true
            } catch (e: SecurityException) { false }
        }
        return false
    }

    fun decline(context: Context): Boolean {
        if (Build.VERSION.SDK_INT >= 28) {
            return try {
                context.getSystemService(android.telecom.TelecomManager::class.java).endCall()
                true
            } catch (e: SecurityException) { false }
        }
        return false
    }
}

/**
 * The notification listener: filters navigation apps (Google Maps, Waze) and
 * forwards their notifications for heuristic parsing on the Dart side; also
 * watches dialer packages while a call rings so the device gets a caller ID.
 */
class NotificationSnifferService : NotificationListenerService() {

    override fun onNotificationPosted(sbn: StatusBarNotification?) {
        if (sbn == null) return
        val pkg = sbn.packageName ?: return
        val extras: Bundle = sbn.notification.extras ?: return

        val title = extras.getCharSequence(android.app.Notification.EXTRA_TITLE)?.toString() ?: ""
        val text = extras.getCharSequence(android.app.Notification.EXTRA_TEXT)?.toString() ?: ""
        val bigText = extras.getCharSequence(android.app.Notification.EXTRA_BIG_TEXT)?.toString() ?: ""

        val isNav = pkg == "com.google.android.apps.maps" || pkg == "com.waze"
        val isDialer = pkg == "com.google.android.dialer" ||
            pkg == "com.samsung.android.incallui" ||
            pkg == "com.android.incallui"

        if (isNav) {
            NavEvents.post(pkg, title, text, bigText)
        } else if (isDialer && title.isNotBlank()) {
            // caller name: dialer notifications read "Incoming call · Jane Doe"
            CallMonitor.emit(1, null, title)
        }
    }

    companion object {
        val streamHandler = object : EventChannel.StreamHandler {
            override fun onListen(args: Any?, events: EventChannel.EventSink?) {
                NavEvents.sink = events
            }
            override fun onCancel(args: Any?) { NavEvents.sink = null }
        }
    }
}

/** Fan-out between the listener service and the Dart EventChannel. */
object NavEvents {
    var sink: EventChannel.EventSink? = null
    private val mainHandler = android.os.Handler(android.os.Looper.getMainLooper())

    fun post(pkg: String, title: String, text: String, bigText: String) {
        sink?.let {
            mainHandler.post {
                it.success(mapOf(
                    "pkg" to pkg,
                    "title" to title,
                    "text" to text,
                    "bigText" to bigText))
            }
        }
    }
}
