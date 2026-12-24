package com.w8msc.moriarty

import android.content.ContentUris
import android.content.ContentValues
import android.content.Context
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document
import android.provider.MediaStore
import android.provider.MediaStore.MediaColumns
import java.io.File
import java.io.FileOutputStream
import java.io.IOException

/** Where contacts are saved. Tests replace it. */
fun interface LogFile {
    /** Adds [record] to the end of the file, after [header] if the file is new. Throws if it can't. */
    fun append(folder: String?, name: String, header: String, record: String)
}

/**
 * Writes to a folder chosen with Android's picker, or to Documents, where apps may keep their own
 * files without asking. Before Android 10 that isn't allowed, so it uses the app's own folder.
 */
class DeviceLogFile(private val context: Context) : LogFile {
    private val resolver = context.contentResolver

    override fun append(folder: String?, name: String, header: String, record: String) = when {
        folder != null -> appendTo(inFolder(Uri.parse(folder), name), header, record)
        Build.VERSION.SDK_INT >= 29 -> appendTo(inDocuments(name), header, record)
        else -> {
            val file = File(context.getExternalFilesDir(Environment.DIRECTORY_DOCUMENTS), name)
            file.appendText((if (file.length() == 0L) header else "") + record)
        }
    }

    private fun appendTo(file: Uri, header: String, record: String) {
        val opened = resolver.openFileDescriptor(file, "wa") ?: throw IOException("Android couldn't open the file")
        opened.use {
            // One write, so that a contact is never left half in the file by a later failure.
            val text = (if (it.statSize == 0L) header else "") + record
            FileOutputStream(it.fileDescriptor).use { out ->
                out.write(text.toByteArray(Charsets.US_ASCII))
                out.flush()
                try { out.fd.sync() } catch (_: IOException) {}  // not every folder can
            }
        }
    }

    @androidx.annotation.RequiresApi(29)
    private fun inDocuments(name: String): Uri {
        val files = MediaStore.Files.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY)
        val folder = Environment.DIRECTORY_DOCUMENTS + "/"
        resolver.query(
            files, arrayOf(MediaColumns._ID),
            "${MediaColumns.DISPLAY_NAME} = ? AND ${MediaColumns.RELATIVE_PATH} = ?", arrayOf(name, folder), null,
        )?.use { if (it.moveToFirst()) return ContentUris.withAppendedId(files, it.getLong(0)) }
        val values = ContentValues().apply {
            put(MediaColumns.DISPLAY_NAME, name)
            put(MediaColumns.MIME_TYPE, MIME)
            put(MediaColumns.RELATIVE_PATH, folder)
        }
        return resolver.insert(files, values) ?: throw IOException("Android couldn't create the file")
    }

    private fun inFolder(tree: Uri, name: String): Uri {
        val id = DocumentsContract.getTreeDocumentId(tree)
        val children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, id)
        resolver.query(children, arrayOf(Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME), null, null, null)
            ?.use {
                while (it.moveToNext())
                    if (it.getString(1) == name) return DocumentsContract.buildDocumentUriUsingTree(tree, it.getString(0))
            } ?: throw IOException("the folder can't be read")
        return DocumentsContract.createDocument(
            resolver, DocumentsContract.buildDocumentUriUsingTree(tree, id), MIME, name,
        ) ?: throw IOException("Android couldn't create the file")
    }

    private companion object {
        const val MIME = "application/octet-stream"  // so that Android keeps the .adi ending
    }
}

/** The folder's name for the screen, such as "Documents/Radio". */
fun folderLabel(folder: String?): String {
    if (folder == null) return if (Build.VERSION.SDK_INT >= 29) "Documents" else "Moriarty's own folder"
    val id = DocumentsContract.getTreeDocumentId(Uri.parse(folder))
    return id.substringAfter(':').ifEmpty { "Top folder" }
}
